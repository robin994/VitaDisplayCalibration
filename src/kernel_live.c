/* Test 6: no file I/O, no display activity on boot, no inversion hook.
 * Explicit requests are processed by a single kernel thread at vblank. */
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysroot.h>
#include <psp2kern/kernel/threadmgr.h>
#include "iftu_live.h"
static VdcConfig cfg;
static VdcLiveState hardware;
static SceUID lock = -1, thread = -1;
static int stop, pending, busy, reason;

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
            if (key == VDC_LIVE_REASON_KEY)
                result = VDC_VALUE_BIAS + reason;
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
        if (!stop && key != VDC_STATUS && key != VDC_INVERT && vdc_validate_value(key, value)) {
            int previous = cfg.values[VDC_ENABLE];
            result = vdc_set_value(&cfg, key, value);
            if (result == 0 && (key == VDC_ENABLE || previous || cfg.values[VDC_ENABLE])) {
                cfg.values[VDC_STATUS] = VDC_PENDING;
                pending = 1;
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
    for (;;) {
        VdcConfig request;
        if (ksceKernelLockMutex(lock, 1, 0) < 0)
            return -1;
        int quit = stop, run = pending;
        if (run) {
            request = cfg;
            pending = 0;
            busy = 1;
        }
        ksceKernelUnlockMutex(lock, 1);
        if (quit)
            break;
        if (run) {
            int rc = vdc_live_hardware(&hardware, &request);
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            busy = 0;
            reason = rc;
            if (rc != VDC_LIVE_OK) {
                /* Fail closed. If rollback is incomplete, another explicit
                 * disable request can attempt it with the original ownership. */
                cfg.values[VDC_ENABLE] = 0;
                pending = 0;
                cfg.values[VDC_STATUS] = rc == VDC_LIVE_FOREIGN ? VDC_UNSUPPORTED : VDC_HW_ERROR;
            } else if (!pending)
                cfg.values[VDC_STATUS] = request.values[VDC_ENABLE] ? VDC_APPLIED : VDC_DISABLED;
            ksceKernelUnlockMutex(lock, 1);
        }
        ksceKernelDelayThread(50000);
    }
    return 0;
}

int module_start(SceSize args, const void *argp);
int _start(SceSize args, const void *argp) __attribute__((weak, alias("module_start")));

int module_start(SceSize args, const void *argp) {
    (void)args;
    (void)argp;
    vdc_defaults(&cfg);
    lock = ksceKernelCreateMutex("VdcLiveLock", 0, 0, 0);
    if (lock < 0)
        return SCE_KERNEL_START_FAILED;
    thread = ksceKernelCreateThread("VdcLiveWorker", worker, 0x10000100, 0x4000, 0, 0, 0);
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
    if (busy || pending || hardware.owned || cfg.values[VDC_ENABLE]) {
        ksceKernelUnlockMutex(lock, 1);
        return SCE_KERNEL_STOP_FAIL;
    }
    stop = 1;
    ksceKernelUnlockMutex(lock, 1);
    SceUInt timeout = 2000000;
    if (ksceKernelWaitThreadEnd(thread, 0, &timeout) < 0)
        return SCE_KERNEL_STOP_FAIL;
    ksceKernelDeleteThread(thread);
    ksceKernelDeleteMutex(lock);
    return SCE_KERNEL_STOP_SUCCESS;
}
