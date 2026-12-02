/* Late-start user-mode service in SceShell, never kernel filesystem I/O. */
#include <stddef.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <taihen.h>
#include "suite_store.h"

static volatile int stop;
static SceUID thread = -1;

void *memcpy(void *dst, const void *src, size_t len) {
    return sceClibMemcpy(dst, src, (SceSize)len);
}

void *memset(void *dst, int c, size_t len) {
    return sceClibMemset(dst, c, (SceSize)len);
}

static void log_state(const char *event, int rc) {
    char line[128];
    int n = sceClibSnprintf(line, sizeof(line), "VDC shell %s %d\n", event, rc);
    if (n <= 0 || n >= (int)sizeof(line))
        return;
    SceUID fd =
        sceIoOpen("ux0:data/vdc-diagnostic.log", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd >= 0) {
        sceIoWrite(fd, line, n);
        sceIoClose(fd);
    }
}

static void report(int value) {
    int rc = vdcSet(VDC_SERVICE_STATUS, value);
    if (rc < 0)
        log_state("report_error", rc);
    log_state("boot_status", value);
}

static int pause_seconds(int n) {
    while (n-- > 0 && !stop)
        sceKernelDelayThread(1000000);
    return stop ? -1 : 0;
}

static int current_temp(const VdcSuitePrefs *p) {
    SceRtcTick utc, local;
    SceDateTime now;
    if (sceRtcGetCurrentTick(&utc) < 0 || sceRtcConvertUtcToLocalTime(&utc, &local) < 0 ||
        sceRtcSetTick(&now, &local) < 0 || now.year < 2000 || now.month < 1 || now.month > 12 ||
        now.day < 1 || now.day > 31 || now.hour > 23 || now.minute > 59 || now.second > 59)
        return 0;
    int leap = now.year % 4 == 0 && (now.year % 100 != 0 || now.year % 400 == 0);
    const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int day = now.day;
    for (int m = 1; m < now.month; m++)
        day += days[m - 1] + (m == 2 && leap);
    int offset = (int)(((int64_t)local.tick - (int64_t)utc.tick) / 60000000);
    return vdc_night_temperature(p, now.hour * 3600 + now.minute * 60 + now.second, day, 365 + leap,
                                 offset);
}

static void auto_start(const VdcSuiteRecord *r) {
    if (!r->prefs.auto_boot || (!r->cfg.values[VDC_ENABLE] && !r->prefs.brightness)) {
        report(VDC_BOOT_IDLE);
        return;
    }
    SceCtrlData pad = {0};
    if (sceCtrlPeekBufferPositive(0, &pad, 1) <= 0 || (pad.buttons & SCE_CTRL_LTRIGGER)) {
        report(VDC_BOOT_SKIPPED);
        return;
    }
    if (vdc_guard_present() != 0) {
        report(VDC_BOOT_BLOCKED);
        return;
    }
    if (vdcSet(VDC_BOOT_CLAIM, 1) < 0) {
        report(VDC_BOOT_SKIPPED);
        return;
    }
    /* Marker is durable before issuing any display write. If the console
     * crashes or reboots during the trial, the next startup is inhibited. */
    uint32_t token = r->sequence ^ 0x7d4367a1u;
    if (vdc_guard_create(token) < 0) {
        vdcSet(VDC_BOOT_ABORT, 1);
        report(VDC_BOOT_BLOCKED);
        return;
    }
    int rc = 0;
    for (int k = 0; k < VDC_KEY_COUNT && rc == 0; k++)
        rc = vdcSet(VDC_BOOT_STAGE_BASE + k, r->cfg.values[k]);
    if (rc == 0)
        rc = vdcSet(VDC_BOOT_STAGE_BASE + VDC_KEY_COUNT, r->prefs.brightness);
    if (rc == 0)
        rc = vdcSet(VDC_SERVICE_TEMP, current_temp(&r->prefs));
    if (rc == 0)
        rc = vdcSet(VDC_BOOT_COMMIT, 1);
    if (rc < 0) {
        vdcSet(VDC_BOOT_ABORT, 1);
        log_state("stage_error", rc);
        /* No display write occurred if the boot transaction never committed.
         * Do not turn an ordinary user cancellation into a boot-loop block. */
        if (vdcGet(VDC_BOOT_COMMITTED) == VDC_VALUE_BIAS && vdc_guard_clear(token) == 0)
            report(VDC_BOOT_SKIPPED);
        else
            report(VDC_BOOT_FAILED);
        return;
    }
    /* Keep a one-minute stability window. Readback is necessary, not a
     * guarantee against a later crash; the warning makes this explicit. */
    int good = 0;
    for (int i = 0; i < 90 && !stop; i++) {
        if (pause_seconds(1) < 0)
            return;
        int color = vdcGet(VDC_STATUS) - VDC_VALUE_BIAS,
            b = vdcGet(VDC_BRIGHTNESS_STATUS) - VDC_VALUE_BIAS;
        int enabled = vdcGet(VDC_ENABLE) - VDC_VALUE_BIAS,
            mode = vdcGet(VDC_BRIGHTNESS_MODE) - VDC_VALUE_BIAS;
        if (color < 0 || b < 0 || color >= VDC_UNSUPPORTED || b >= VDC_UNSUPPORTED) {
            report(VDC_BOOT_FAILED);
            return;
        }
        int expected_color = r->cfg.values[VDC_ENABLE] ? VDC_APPLIED : VDC_DISABLED;
        int expected_b = r->prefs.brightness ? VDC_APPLIED : VDC_DISABLED;
        if (color == expected_color && b == expected_b && enabled == r->cfg.values[VDC_ENABLE] &&
            mode == r->prefs.brightness)
            good++;
        else
            good = 0;
        if (good >= 60) {
            report(vdc_guard_clear(token) == 0 ? VDC_BOOT_APPLIED : VDC_BOOT_BLOCKED);
            return;
        }
    }
    report(VDC_BOOT_FAILED);
}

static int service(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    if (pause_seconds(10) < 0)
        return 0;
    /* The kernel's authoritative shell PID may not be registered while
     * module_start is called. Handshake from the worker after LiveArea starts. */
    int handshake = -1;
    for (int i = 0; i < 30 && !stop; i++) {
        handshake = vdcGet(VDC_BOOT_STATUS);
        if (handshake >= VDC_VALUE_BIAS)
            break;
        if (pause_seconds(2) < 0)
            return 0;
    }
    log_state("worker_kernel_status", handshake);
    if (handshake < VDC_VALUE_BIAS)
        return 0;
    VdcSuiteRecord r;
    int slot = -1;
    /* Shell starts before ux0 may be mounted. Retry read-only until ready.
     * Missing consent or an invalid record always means no boot apply. */
    int result = -1;
    for (int i = 0; i < 12 && !stop; i++) {
        result = vdc_store_load(&r, &slot, 1);
        if (result == 0)
            break;
        if (pause_seconds(5) < 0)
            return 0;
    }
    log_state("record_load", result);
    if (result == 0)
        auto_start(&r);
    else if (result < 0)
        report(VDC_BOOT_BLOCKED);
    while (!stop) {
        /* A Settings write can temporarily leave one slot unreadable.
         * Preserve the previous output rather than flashing back to neutral. */
        if (vdc_store_load(&r, &slot, 1) == 0) {
            int target = current_temp(&r.prefs);
            int manual = vdcGet(VDC_TEMP) - VDC_VALUE_BIAS;
            int current = vdcGet(VDC_EFFECTIVE_TEMP) - VDC_VALUE_BIAS;
            int enabled = vdcGet(VDC_ENABLE) - VDC_VALUE_BIAS;
            if (manual >= 3000 && manual <= 10000 && current >= 3000 && current <= 10000) {
                int wanted = target ? target : manual;
                int next = enabled == 1 ? vdc_night_slew(current, wanted, 10) : wanted;
                vdcSet(VDC_SERVICE_TEMP, !target && next == manual ? 0 : next);
            }
        }
        if (pause_seconds(10) < 0)
            break;
    }
    return 0;
}

int module_start(SceSize argc, const void *args);
int _start(SceSize argc, const void *args) __attribute__((weak, alias("module_start")));

int module_start(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    log_state("module_start", 0);
    tai_module_info_t info = {0};
    info.size = sizeof(info);
    int rc = taiGetModuleInfo("SceShell", &info);
    log_state("shell_module", rc);
    if (rc < 0)
        return SCE_KERNEL_START_FAILED;
    thread = sceKernelCreateThread("VdcShellService", service, 0x10000100, 0x5000, 0, 0, 0);
    if (thread < 0)
        return SCE_KERNEL_START_FAILED;
    if (sceKernelStartThread(thread, 0, 0) < 0) {
        sceKernelDeleteThread(thread);
        return SCE_KERNEL_START_FAILED;
    }
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    stop = 1;
    SceUInt timeout = 2000000;
    if (thread >= 0 && sceKernelWaitThreadEnd(thread, 0, &timeout) < 0)
        return SCE_KERNEL_STOP_FAIL;
    if (thread >= 0)
        sceKernelDeleteThread(thread);
    return SCE_KERNEL_STOP_SUCCESS;
}
