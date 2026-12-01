/* Test 4: previously verified scalar syscall RAM interface, plus one explicit
 * read-only hardware capture on a kernel worker. No kernel file I/O. */
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysroot.h>
#include <psp2kern/kernel/threadmgr.h>
#include "vdc.h"
#include "iftu_probe.h"
static VdcConfig cfg;
static SceUID lock = -1, thread = -1;
static int stop, probe_state;
static uint32_t words[VDC_PROBE_WORDS];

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

int vdcGet(int key) {
    int state, result = -1;
    ENTER_SYSCALL(state);
    if (authorized() && ksceKernelLockMutex(lock, 1, 0) >= 0) {
        if (!stop) {
            if (key == VDC_DIAG_PROBE_KEY)
                result = VDC_VALUE_BIAS + probe_state;
            else if (key >= 0 && key < VDC_KEY_COUNT)
                result = VDC_VALUE_BIAS + cfg.values[key];
            else if (probe_state >= 2 && key >= VDC_PROBE_WORD_BASE &&
                     key < VDC_PROBE_WORD_BASE + 2 * VDC_PROBE_WORDS) {
                unsigned i = (unsigned)(key - VDC_PROBE_WORD_BASE);
                result = VDC_VALUE_BIAS + (int)((words[i / 2] >> (16 * (i % 2))) & 0xffffu);
            }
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
        if (!stop) {
            if (key == VDC_DIAG_PROBE_KEY && value >= 0 && value <= 3) {
                if (value == 1 && probe_state != 1)
                    probe_state = 1;
                result = 0;
            } else if (key != VDC_ENABLE && key != VDC_INVERT && key != VDC_STATUS &&
                       vdc_validate_value(key, value))
                result = vdc_set_value(&cfg, key, value);
        }
        ksceKernelUnlockMutex(lock, 1);
    }
    EXIT_SYSCALL(state);
    return result;
}

static int worker(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    for (;;) {
        if (ksceKernelLockMutex(lock, 1, 0) < 0)
            return -1;
        int quit = stop, pending = probe_state == 1;
        ksceKernelUnlockMutex(lock, 1);
        if (quit)
            break;
        if (pending) {
            uint32_t captured[VDC_PROBE_WORDS];
            int rc = vdc_iftu_probe(captured);
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            for (int i = 0; i < VDC_PROBE_WORDS; i++)
                words[i] = captured[i];
            probe_state = rc < 0 ? 3 : 2;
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
    lock = ksceKernelCreateMutex("VdcProbeLock", 0, 0, 0);
    if (lock < 0)
        return SCE_KERNEL_START_FAILED;
    thread = ksceKernelCreateThread("VdcProbeWorker", worker, 0x10000100, 0x4000, 0, 0, 0);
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
