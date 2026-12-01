/* Test 2: no display APIs, callbacks, MMIO mappings, or panel writes.
 * User syscalls only validate and mutate RAM. A separate kernel thread
 * owns all file I/O, and writes only when explicitly requested. */
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysroot.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/io/fcntl.h>
#include "vdc.h"
#include "diagnostic_record.h"
static VdcConfig cfg, snapshot;
static SceUID lock = -1, thread = -1;
static int ready, stop, save_state;
static int slot = -1;
static uint32_t sequence;
static const char *const paths[] = {"ur0:tai/vdc-test2-a.cfg", "ur0:tai/vdc-test2-b.cfg"};

static int authorized(void) {
    char title[32] = {0};
    const char expected[] = "NPXS10015";
    if (ksceKernelSysrootGetProcessTitleId(ksceKernelGetProcessId(), title, sizeof(title)) < 0)
        return 0;
    for (unsigned i = 0; i < sizeof(expected); i++)
        if (title[i] != expected[i])
            return 0;
    return 1;
}

static int read_record(int i, VdcTestRecord *r) {
    SceUID fd = ksceIoOpen(paths[i], SCE_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    int n = ksceIoRead(fd, r, sizeof(*r));
    unsigned char extra;
    int tail = ksceIoRead(fd, &extra, 1);
    ksceIoClose(fd);
    return n == (int)sizeof(*r) && tail == 0 && vdc_test_record_valid(r);
}

static int write_record(const VdcConfig *value) {
    VdcTestRecord record, verify;
    int target = slot == 0 ? 1 : 0;
    vdc_test_record_make(&record, sequence + 1, value);
    SceUID fd = ksceIoOpen(paths[target], SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0600);
    if (fd < 0)
        return -1;
    int n = ksceIoWrite(fd, &record, sizeof(record));
    int rc = ksceIoClose(fd);
    if (n != (int)sizeof(record) || rc < 0 || !read_record(target, &verify) ||
        verify.checksum != record.checksum || verify.sequence != record.sequence)
        return -1;
    slot = target;
    sequence = record.sequence;
    return 0;
}

int vdcGet(int key) {
    int state, result = -1;
    ENTER_SYSCALL(state);
    if (authorized() && ksceKernelLockMutex(lock, 1, 0) >= 0) {
        if (ready && !stop) {
            if (key == VDC_DIAG_SAVE_KEY)
                result = VDC_VALUE_BIAS + save_state;
            else if (key >= 0 && key < VDC_KEY_COUNT)
                result = VDC_VALUE_BIAS + cfg.values[key];
        }
        ksceKernelUnlockMutex(lock, 1);
    }
    EXIT_SYSCALL(state);
    return result;
}

int vdcSet(int key, int value) {
    int state, result = -1;
    ENTER_SYSCALL(state);
    if (authorized() && ksceKernelLockMutex(lock, 1, 0) >= 0) {
        if (ready && !stop) {
            if (key == VDC_DIAG_SAVE_KEY && value >= 0 && value <= 3) {
                if (value == 1 && save_state != 1) {
                    snapshot = cfg;
                    save_state = 1;
                }
                result = 0;
            } else if (key != VDC_ENABLE && key != VDC_INVERT && key != VDC_STATUS &&
                       vdc_validate_value(key, value)) {
                result = vdc_set_value(&cfg, key, value);
                if (save_state != 1)
                    save_state = 0;
            }
        }
        ksceKernelUnlockMutex(lock, 1);
    }
    EXIT_SYSCALL(state);
    return result;
}

static int worker(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    VdcTestRecord a, b;
    int va = read_record(0, &a), vb = read_record(1, &b);
    if (ksceKernelLockMutex(lock, 1, 0) < 0)
        return -1;
    if (va || vb) {
        slot = vb && (!va || vdc_test_newer(b.sequence, a.sequence)) ? 1 : 0;
        const VdcTestRecord *r = slot ? &b : &a;
        cfg = r->cfg;
        sequence = r->sequence;
        save_state = 2;
    }
    ready = 1;
    ksceKernelUnlockMutex(lock, 1);
    for (;;) {
        if (ksceKernelLockMutex(lock, 1, 0) < 0)
            return -1;
        int quit = stop, pending = save_state == 1;
        VdcConfig value;
        if (pending)
            value = snapshot;
        ksceKernelUnlockMutex(lock, 1);
        if (quit)
            break;
        if (pending) {
            int rc = write_record(&value);
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            save_state = rc < 0 ? 3 : 2;
            if (rc == 0)
                for (int i = 0; i < VDC_KEY_COUNT; i++)
                    if (value.values[i] != cfg.values[i]) {
                        save_state = 0;
                        break;
                    }
            ksceKernelUnlockMutex(lock, 1);
        }
        ksceKernelDelayThread(100000);
    }
    return 0;
}

int module_start(SceSize args, const void *argp);
int _start(SceSize args, const void *argp) __attribute__((weak, alias("module_start")));

int module_start(SceSize args, const void *argp) {
    (void)args;
    (void)argp;
    vdc_defaults(&cfg);
    lock = ksceKernelCreateMutex("VdcTestLock", 0, 0, 0);
    if (lock < 0)
        return SCE_KERNEL_START_FAILED;
    thread = ksceKernelCreateThread("VdcTestWorker", worker, 0x10000100, 0x4000, 0, 0, 0);
    if (thread < 0 || ksceKernelStartThread(thread, 0, 0) < 0) {
        if (thread >= 0)
            ksceKernelDeleteThread(thread);
        ksceKernelDeleteMutex(lock);
        return SCE_KERNEL_START_FAILED;
    }
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize args, const void *argp) {
    (void)args;
    (void)argp;
    if (ksceKernelLockMutex(lock, 1, 0) < 0)
        return SCE_KERNEL_STOP_FAIL;
    stop = 1;
    ksceKernelUnlockMutex(lock, 1);
    SceUInt timeout = 2000000;
    if (ksceKernelWaitThreadEnd(thread, 0, &timeout) < 0)
        return SCE_KERNEL_STOP_FAIL;
    ksceKernelDeleteThread(thread);
    ksceKernelDeleteMutex(lock);
    return SCE_KERNEL_STOP_SUCCESS;
}
