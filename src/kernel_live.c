/* Test 6: no file I/O, no display activity on boot, no inversion hook.
 * Explicit requests are processed by a single kernel thread at vblank. */
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysroot.h>
#include <psp2kern/kernel/threadmgr.h>
#include "iftu_live.h"
#ifdef VDC_SUITE
#include "suite.h"
#include "brightness.h"
#include "power_lifecycle.h"
static int brightness_mode, brightness_pending, brightness_status;
static unsigned power_resumes;
#endif
static VdcConfig cfg;
static VdcLiveState hardware;
static SceUID lock = -1, thread = -1;
static int stop, pending, busy, reason;

#ifdef VDC_BOOT_READ_PROBE
#include <psp2kern/io/fcntl.h>
#include "boot_read.h"
static VdcBootReadResult boot_read;

static int read_exact_path(const char *path, void *data, unsigned size) {
    SceUID fd = ksceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0)
        return fd;
    int n = ksceIoRead(fd, data, size);
    unsigned char extra;
    int tail = n == (int)size ? ksceIoRead(fd, &extra, 1) : 0;
    int close = ksceIoClose(fd);
    if (n < 0)
        return n;
    if (tail < 0)
        return tail;
    if (close < 0)
        return close;
    return n == (int)size && !tail ? 0 : VDC_READ_INVALID;
}

static int read_record_path(const char *path, VdcSuiteRecord *r) {
    return read_exact_path(path, r, sizeof(*r));
}

static int read_saved_record(int slot, VdcSuiteRecord *r) {
    static const char *const paths[] = {"ux0:data/vdc-suite-a.cfg", "ux0:data/vdc-suite-b.cfg"};
    return read_record_path(paths[slot], r);
}
#endif

#ifdef VDC_BOOT_AUTO
#include "boot_auto.h"
#include "boot_ready.h"
#include "diagnostic_record.h"
#include <psp2kern/display.h>
#include <taihen.h>
static int auto_status, auto_cancelled;
static VdcBootReady auto_ready;
static SceUID (*shell_pid_fn)(void);
static int (*io_write_fn)(SceUID, const void *, SceSize);
static int (*io_sync_fn)(SceUID, int *);
static int (*io_remove_fn)(const char *);
static int readiness_resolved;
static VdcAutoReport auto_report;

int module_get_export_func(SceUID pid, const char *name, uint32_t library, uint32_t function,
                           uintptr_t *address);

/* Late resolution avoids introducing mandatory imports into module_start. */
static int resolve_readiness(void) {
    if (!readiness_resolved) {
        uintptr_t pid = 0;
        readiness_resolved = 1;
        if (module_get_export_func(KERNEL_PID, "SceSysmem", 0x2ED7F97Au, 0x05093E7Bu, &pid) >= 0 &&
            pid)
            shell_pid_fn = (SceUID (*)(void))pid;
    }
    return shell_pid_fn != 0;
}

static int resolve_storage(void) {
    uintptr_t write = 0, sync = 0, remove = 0;
    if (module_get_export_func(KERNEL_PID, "SceIofilemgr", 0x40FD29C7u, 0x21EE91F0u, &write) < 0 ||
        module_get_export_func(KERNEL_PID, "SceIofilemgr", 0x40FD29C7u, 0x338DCD68u, &sync) < 0 ||
        module_get_export_func(KERNEL_PID, "SceIofilemgr", 0x40FD29C7u, 0x0D7BB3E1u, &remove) < 0 ||
        !write || !sync || !remove)
        return 0;
    io_write_fn = (int (*)(SceUID, const void *, SceSize))write;
    io_sync_fn = (int (*)(SceUID, int *))sync;
    io_remove_fn = (int (*)(const char *))remove;
    return 1;
}

static int sample_readiness(VdcBootReady *r) {
    uint32_t epoch = vdc_power_snapshot();
    if (VDC_POWER_PHASE(epoch) != VDC_POWER_ACTIVE) {
        vdc_ready_reset(r, VDC_READY_WAIT);
        return 0;
    }
    if (!resolve_readiness()) {
        vdc_ready_reset(r, VDC_READY_NO_EXPORT);
        return 0;
    }
    int shell = shell_pid_fn();
    int head = ksceDisplayGetPrimaryHead();
    int count = head == 0 && vdc_power_snapshot() == epoch ? ksceDisplayGetVcountInternal(0) : -1;
    if (vdc_power_snapshot() != epoch) {
        vdc_ready_reset(r, VDC_READY_WAIT);
        return 0;
    }
    return vdc_ready_sample(r, shell, head, count);
}

/* Small best-effort report, separate from the durable safety marker. No
 * Settings process or open menu is needed to retrieve the result over FTP. */
static void report_auto(int phase, int detail, int status, int enabled) {
    auto_report.phase = phase;
    auto_report.detail = detail;
    auto_report.status = status;
    auto_report.enabled = enabled;
    if (!io_write_fn || !vdc_power_active())
        return;
    SceUID fd = ksceIoOpen(VDC_AUTO_REPORT, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd >= 0) {
        (void)io_write_fn(fd, &auto_report, sizeof(auto_report));
        (void)ksceIoClose(fd);
    }
}

static int create_auto_guard(const char *path, const VdcSuiteRecord *record) {
    if (!vdc_power_active())
        return -1;
    report_auto(VDC_AUTO_PHASE_GUARD_OPEN, 0, VDC_AUTO_CHECK, 0);
    SceUID fd = ksceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0666);
    if (fd < 0)
        return fd;
    int n = io_write_fn(fd, record, sizeof(*record));
    int rc = n == (int)sizeof(*record) ? 0 : n < 0 ? n : VDC_READ_INVALID;
    if (rc == 0) {
        report_auto(VDC_AUTO_PHASE_GUARD_SYNC, 0, VDC_AUTO_CHECK, 0);
        int result = 0;
        rc = io_sync_fn(fd, &result);
        if (rc >= 0 && result < 0)
            rc = result;
    }
    int close = ksceIoClose(fd);
    if (rc < 0)
        return rc;
    return close < 0 ? close : 0;
}

static int remove_auto_guard(const char *path) {
    return vdc_power_active() ? io_remove_fn(path) : -1;
}

static const VdcAutoIo auto_io = {read_record_path, create_auto_guard, remove_auto_guard};

/* A strict current record wins. Only two genuinely missing suite slots allow
 * migration from the known v0.1.0 record format. Corruption fails closed. */
static int load_auto_record(VdcSuiteRecord *saved, int *slot) {
    if (slot)
        *slot = -1;
    VdcBootReadResult r;
    vdc_boot_read(read_saved_record, &r);
    if (r.status == VDC_READ_OK) {
        if (slot)
            *slot = r.slot - 1;
        return read_saved_record(r.slot - 1, saved) == 0 && saved->sequence == r.sequence &&
                       vdc_suite_record_valid(saved)
                   ? 0
                   : VDC_READ_INVALID;
    }
    if (r.error[0] != VDC_READ_MISSING || r.error[1] != VDC_READ_MISSING)
        return VDC_READ_INVALID;
    const char *const paths[] = {"ux0:data/vdc-test3-a.cfg", "ux0:data/vdc-test3-b.cfg"};
    VdcTestRecord old[2];
    int valid[2];
    for (int i = 0; i < 2; i++) {
        int rc = read_exact_path(paths[i], &old[i], sizeof(old[i]));
        valid[i] = rc == 0 && vdc_test_record_valid(&old[i]);
        if (!valid[i] && rc != VDC_READ_MISSING)
            return VDC_READ_INVALID;
    }
    if (!valid[0] && !valid[1])
        return VDC_READ_MISSING;
    int i = valid[1] && (!valid[0] || vdc_test_newer(old[1].sequence, old[0].sequence));
    VdcSuitePrefs p;
    vdc_suite_defaults(&p);
    vdc_suite_record_make(saved, old[i].sequence, &old[i].cfg, &p);
    return 0;
}
#endif

#ifdef VDC_QUICK_API
#include "quick_profile.h"
static int quick_queued, quick_running, quick_selection, quick_status, quick_revision,
    settings_editing;
static int quick_custom_available;
static const char *const main_paths[] = {"ux0:data/vdc-suite-a.cfg", "ux0:data/vdc-suite-b.cfg"};
static const char *const custom_paths[] = {VDC_CUSTOM_A, VDC_CUSTOM_B};

static int quick_shell(void) {
    SceUID pid = shell_pid_fn ? shell_pid_fn() : -1;
    return pid > 0 && pid == ksceKernelGetProcessId();
}

static int read_custom_record(int slot, VdcSuiteRecord *r) {
    int rc = read_record_path(custom_paths[slot], r);
    if (rc == 0 && r->cfg.values[VDC_PROFILE] != VDC_CUSTOM)
        return VDC_READ_INVALID;
    return rc;
}

static int quick_load_custom(VdcSuiteRecord *r, int *slot) {
    VdcBootReadResult selection;
    vdc_boot_read(read_custom_record, &selection);
    *slot = -1;
    if (selection.status != VDC_READ_OK)
        return selection.error[0] == VDC_READ_MISSING && selection.error[1] == VDC_READ_MISSING
                   ? VDC_READ_MISSING
                   : VDC_READ_INVALID;
    *slot = selection.slot - 1;
    return read_custom_record(*slot, r) == 0 && vdc_suite_record_valid(r) &&
                   r->sequence == selection.sequence
               ? 0
               : VDC_READ_INVALID;
}

/* The single worker owns this transaction. Settings edits are excluded by
 * the narrow BEGIN/END gate. Never overwrite the newest valid slot. */
static int quick_save_record(const char *path, const VdcSuiteRecord *r) {
    if (!vdc_power_active() || !vdc_suite_record_valid(r) || !io_write_fn || !io_sync_fn)
        return -1;
    SceUID fd = ksceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0)
        return fd;
    int n = io_write_fn(fd, r, sizeof(*r));
    int detail = 0;
    int rc = n == (int)sizeof(*r) ? io_sync_fn(fd, &detail) : -1;
    int closed = ksceIoClose(fd);
    VdcSuiteRecord verify;
    return rc >= 0 && detail >= 0 && closed >= 0 && read_record_path(path, &verify) == 0 &&
                   vdc_suite_record_valid(&verify) && verify.sequence == r->sequence &&
                   verify.checksum == r->checksum
               ? 0
               : -1;
}

typedef struct {
    VdcConfig request;
    int status, hardware_result, touched, custom_available;
} QuickResult;

static QuickResult quick_apply(int profile, const VdcConfig *current) {
    QuickResult result = {0};
    result.status = VDC_QUICK_ERROR;
    result.request = *current;
    result.hardware_result = VDC_LIVE_OK;
    uint32_t epoch = vdc_power_snapshot();
    if (VDC_POWER_PHASE(epoch) != VDC_POWER_ACTIVE) {
        result.status = VDC_QUICK_PENDING;
        return result;
    }
    VdcSuiteRecord saved, custom;
    int slot, custom_slot;
    int rc = load_auto_record(&saved, &slot);
    if (rc == VDC_READ_MISSING) {
        VdcSuitePrefs p;
        vdc_suite_defaults(&p);
        vdc_suite_record_make(&saved, 0, current, &p);
    } else if (rc < 0)
        return result;
    if (!resolve_storage()) {
        result.status = VDC_QUICK_SAVE_ERROR;
        return result;
    }
    int custom_rc = quick_load_custom(&custom, &custom_slot);
    VdcConfig last_custom;
    int have_custom = 0;
    if (current->values[VDC_PROFILE] == VDC_CUSTOM) {
        last_custom = *current;
        have_custom = 1;
    } else if (saved.cfg.values[VDC_PROFILE] == VDC_CUSTOM) {
        last_custom = saved.cfg;
        have_custom = 1;
    } else if (custom_rc == 0) {
        last_custom = custom.cfg;
        have_custom = 1;
    }
    result.custom_available = have_custom;
    if (vdc_quick_request(profile, current, have_custom ? &last_custom : 0, &result.request) < 0)
        return result;
    /* Preserve the last custom values before replacing them by a preset. */
    if (profile != VDC_CUSTOM && have_custom &&
        (current->values[VDC_PROFILE] == VDC_CUSTOM ||
         saved.cfg.values[VDC_PROFILE] == VDC_CUSTOM)) {
        if (custom_rc != 0 && custom_rc != VDC_READ_MISSING)
            return result;
        VdcSuiteRecord backup;
        vdc_suite_record_make(&backup, saved.sequence + 1, &last_custom, &saved.prefs);
        if (quick_save_record(custom_paths[custom_slot == 0 ? 1 : 0], &backup) < 0) {
            result.status = VDC_QUICK_SAVE_ERROR;
            return result;
        }
    }
    if (!vdc_panel_active()) {
        if (vdc_power_snapshot() != epoch)
            result.status = VDC_QUICK_PENDING;
        return result;
    }
    result.touched = 1;
    result.hardware_result = vdc_live_hardware(&hardware, &result.request);
    if (result.hardware_result == VDC_LIVE_DEFERRED) {
        result.touched = 0;
        if (vdc_power_snapshot() != epoch)
            result.status = VDC_QUICK_PENDING;
        return result;
    }
    if (result.hardware_result != VDC_LIVE_OK)
        return result;
    /* If suspend began after a successful hardware update, keep the request
     * queued until wake so the selected profile can still be saved. */
    if (vdc_power_snapshot() != epoch) {
        result.status = VDC_QUICK_PENDING;
        return result;
    }
    VdcSuiteRecord next;
    saved.prefs.auto_boot = 0;
    vdc_suite_record_make(&next, saved.sequence + 1, &result.request, &saved.prefs);
    result.status = quick_save_record(main_paths[slot == 0 ? 1 : 0], &next) == 0
                        ? VDC_QUICK_APPLIED
                        : VDC_QUICK_SAVE_ERROR;
    if (result.status == VDC_QUICK_SAVE_ERROR && vdc_power_snapshot() != epoch)
        result.status = VDC_QUICK_PENDING;
    return result;
}
#endif

static int caller(void) {
    SceUID pid = ksceKernelGetProcessId();
    char title[32] = {0};
    if (ksceKernelSysrootGetProcessTitleId(pid, title, sizeof(title)) < 0)
        return 0;
    const char settings[] = "NPXS10015";
    unsigned s = 0;
    for (unsigned i = 0; i < sizeof(settings); i++)
        s |= (unsigned)(title[i] ^ settings[i]);
    return s == 0;
}

int vdcGet(int key) {
    int state, result = -1;
    ENTER_SYSCALL(state);
    int settings = caller();
#ifdef VDC_QUICK_API
    int shell = (key == VDC_QUICK_PROFILE || key == VDC_QUICK_STATUS ||
                 key == VDC_QUICK_CUSTOM_AVAILABLE) &&
                quick_shell();
    if ((settings || shell) && ksceKernelLockMutex(lock, 1, 0) >= 0) {
        if (!stop) {
            if (key == VDC_QUICK_PROFILE)
                result = VDC_VALUE_BIAS + cfg.values[VDC_PROFILE];
            else if (key == VDC_QUICK_STATUS)
                result = VDC_VALUE_BIAS + quick_status;
            else if (key == VDC_QUICK_CUSTOM_AVAILABLE)
                result = VDC_VALUE_BIAS +
                         (quick_custom_available || cfg.values[VDC_PROFILE] == VDC_CUSTOM);
            else if (settings && key == VDC_QUICK_REVISION)
                result = VDC_VALUE_BIAS + quick_revision;
            else if (settings) {
#else
    if (settings && ksceKernelLockMutex(lock, 1, 0) >= 0) {
        if (!stop) {
#endif
#ifdef VDC_BOOT_AUTO
                if (key == VDC_AUTO_STATUS)
                    result = VDC_VALUE_BIAS + auto_status;
                else if (key == VDC_AUTO_READY_STATUS)
                    result = VDC_VALUE_BIAS + auto_ready.status;
                else if (key == VDC_AUTO_READY_SAMPLES)
                    result = VDC_VALUE_BIAS + (int)auto_ready.samples;
                else
#endif
#ifdef VDC_BOOT_READ_PROBE
                    if (key >= VDC_BOOT_READ_STATUS && key <= VDC_BOOT_READ_B_HI)
                    result = VDC_VALUE_BIAS + vdc_boot_read_get(&boot_read, key);
                else
#endif
#ifdef VDC_SUITE
                    if (key == VDC_BRIGHTNESS_MODE)
                    result = VDC_VALUE_BIAS + brightness_mode;
                else if (key == VDC_BRIGHTNESS_STATUS)
                    result = VDC_VALUE_BIAS + brightness_status;
                else if (key == VDC_POWER_STATUS_KEY)
                    result = VDC_VALUE_BIAS + VDC_POWER_PHASE(vdc_power_snapshot());
                else if (key == VDC_POWER_GENERATION_KEY)
                    result = VDC_VALUE_BIAS + (VDC_POWER_GENERATION(vdc_power_snapshot()) & 0x7fff);
                else if (key == VDC_POWER_RESUMES_KEY)
                    result = VDC_VALUE_BIAS + (power_resumes & 0x7fff);
                else
#endif
                    if (key == VDC_LIVE_REASON_KEY)
                    result = VDC_VALUE_BIAS + reason;
                else if (key >= 0 && key < VDC_KEY_COUNT)
                    result = VDC_VALUE_BIAS + cfg.values[key];
            }
#ifdef VDC_QUICK_API
        }
#endif
        ksceKernelUnlockMutex(lock, 1);
    }
    EXIT_SYSCALL(state);
    return result;
}

int vdcSet(int key, int value) {
    int state, result = -1;
    ENTER_SYSCALL(state);
    int role = caller();
#ifdef VDC_QUICK_API
    int quick = key == VDC_QUICK_SELECT && quick_shell();
    if ((role || quick) && ksceKernelLockMutex(lock, 1, 0) >= 0) {
        if (quick) {
            if (!stop && !settings_editing && !quick_running && !quick_queued && !busy &&
                !pending && !brightness_pending && vdc_power_active() &&
                auto_status != VDC_AUTO_CHECK && auto_status != VDC_AUTO_APPLY &&
                vdc_validate_value(VDC_PROFILE, value)) {
                auto_cancelled = 1;
                if (auto_status == VDC_AUTO_WAIT)
                    auto_status = VDC_AUTO_SKIPPED;
                quick_selection = value;
                quick_status = VDC_QUICK_PENDING;
                quick_queued = 1;
                result = 0;
            }
        } else if (role && key == VDC_QUICK_EDIT_BEGIN) {
            if (!stop && value == 1 && !settings_editing && !quick_running && !quick_queued &&
                auto_status != VDC_AUTO_CHECK && auto_status != VDC_AUTO_APPLY) {
                settings_editing = 1;
                result = 0;
            }
        } else if (role && key == VDC_QUICK_EDIT_END) {
            if (value == 1) {
                settings_editing = 0;
                result = 0;
            }
        } else if (quick_running || quick_queued) {
            /* All normal mutations wait for the quick-profile transaction. */
        } else
#else
    if (role && ksceKernelLockMutex(lock, 1, 0) >= 0) {
#endif
#ifdef VDC_BOOT_AUTO
            if (!stop && key == VDC_AUTO_CANCEL && value == 1) {
            if (auto_status != VDC_AUTO_CHECK && auto_status != VDC_AUTO_APPLY) {
                auto_cancelled = 1;
                if (auto_status == VDC_AUTO_WAIT)
                    auto_status = VDC_AUTO_SKIPPED;
                result = 0;
            }
        } else if (auto_status == VDC_AUTO_CHECK || auto_status == VDC_AUTO_APPLY) {
            /* Let a guarded boot transaction finish before any manual edit. */
        } else
#endif
#ifdef VDC_SUITE
            if (!stop && role == 1 && key == VDC_BRIGHTNESS_MODE && value >= 0 &&
                value <= VDC_BRIGHTNESS_LCD_CURVE) {
            brightness_mode = value;
            brightness_pending = 1;
            brightness_status = VDC_PENDING;
            result = 0;
        } else
#endif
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
#ifdef VDC_SUITE
    VdcPowerSettle settle = {0};
    /* Let the boot-time plugin loader finish its immediate work before
     * attempting to resolve and install the native event hook. */
    ksceKernelDelayThread(1000000);
    (void)vdc_power_install();
    uint32_t last_active_power = vdc_power_snapshot();
    if (ksceKernelLockMutex(lock, 1, 0) < 0)
        return -1;
    busy = 0;
    ksceKernelUnlockMutex(lock, 1);
#endif
#ifdef VDC_BOOT_READ_PROBE
    unsigned ticks = 0;
#endif
#ifdef VDC_BOOT_AUTO
    unsigned ready_ticks = 0;
    int auto_inflight = 0;
    VdcSuiteRecord inflight_saved;
    VdcConfig inflight_request;
    int inflight_shell = -1;
#endif
    for (;;) {
#ifdef VDC_SUITE
        int power_ready = vdc_power_poll(&settle);
        uint32_t power_word = vdc_power_snapshot();
        if (!power_ready || VDC_POWER_PHASE(power_word) != VDC_POWER_ACTIVE) {
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            int quit = stop;
            if (VDC_POWER_PHASE(power_word) == VDC_POWER_UNAVAILABLE) {
                /* Missing export/hook must never silently fall back to raw
                 * display access. Settings can still show diagnostics. */
                if (cfg.values[VDC_ENABLE] || pending)
                    cfg.values[VDC_STATUS] = VDC_HW_ERROR;
                cfg.values[VDC_ENABLE] = 0;
                pending = 0;
                if (brightness_pending)
                    brightness_status = VDC_HW_ERROR;
                brightness_pending = brightness_mode = 0;
#ifdef VDC_BOOT_AUTO
                if (auto_status == VDC_AUTO_WAIT)
                    auto_status = VDC_AUTO_ERROR;
#endif
            } else if (cfg.values[VDC_ENABLE] || hardware.owned) {
                cfg.values[VDC_STATUS] = VDC_PENDING;
            }
#ifdef VDC_BOOT_AUTO
            ready_ticks = 0;
            if (auto_status == VDC_AUTO_WAIT)
                vdc_ready_reset(&auto_ready, VDC_READY_WAIT);
#endif
            ksceKernelUnlockMutex(lock, 1);
            if (quit)
                break;
            ksceKernelDelayThread(VDC_POWER_PHASE(power_word) == VDC_POWER_SETTLING ? 50000
                                                                                    : 250000);
            continue;
        }
#endif
        VdcConfig request;
        if (ksceKernelLockMutex(lock, 1, 0) < 0)
            return -1;
#ifdef VDC_SUITE
        /* One reapply per completed power generation, using the current RAM
         * request. Preserve ownership: the stock driver may have kept or
         * reset either plane. Never reload disk over a newer manual edit. */
        if (VDC_POWER_GENERATION(power_word) != VDC_POWER_GENERATION(last_active_power)) {
            power_resumes++;
            if (vdc_power_needs_restore(last_active_power, power_word, cfg.values[VDC_ENABLE],
                                        hardware.owned)
#ifdef VDC_BOOT_AUTO
                && !auto_inflight
#endif
#ifdef VDC_QUICK_API
                && !quick_queued
#endif
            ) {
                pending = 1;
                cfg.values[VDC_STATUS] = VDC_PENDING;
            }
#ifdef VDC_BOOT_AUTO
            ready_ticks = 0;
            if (auto_status == VDC_AUTO_WAIT)
                vdc_ready_reset(&auto_ready, VDC_READY_WAIT);
#endif
        }
        last_active_power = power_word;
#endif
        int quit = stop, run = pending;
#ifdef VDC_SUITE
        int b_run = brightness_pending, b_request = brightness_mode;
        brightness_pending = 0;
        if (b_run)
            busy = 1;
#endif
        if (run) {
            request = cfg;
            pending = 0;
            busy = 1;
        }
#ifdef VDC_BOOT_READ_PROBE
        /* Standalone diagnostic builds retain the original 30-second probe.
         * Auto builds read at the end of the readiness window instead of
         * waiting 30 seconds before even observing the display. If a manual
         * action cancelled auto-start, retain the delayed diagnostic probe. */
        if (ticks < 600)
            ticks++;
        int probe = !quit && ticks == 600 && !busy && boot_read.status == VDC_READ_WAITING;
#ifdef VDC_BOOT_AUTO
        probe = probe && (auto_cancelled || auto_status == VDC_AUTO_SKIPPED);
#endif
        if (probe) {
            boot_read.status = VDC_READ_RUNNING;
            busy = 1;
        }
#endif
#ifdef VDC_QUICK_API
        int quick_run = !quit && quick_queued && !busy && !settings_editing;
        int profile = quick_selection;
        VdcConfig quick_current;
        if (quick_run) {
            quick_current = cfg;
            quick_queued = 0;
            quick_running = 1;
            busy = 1;
        }
#endif
#ifdef VDC_BOOT_AUTO
        int trial = 0;
        int continue_auto = !quit && auto_inflight && !busy;
        if (continue_auto)
            busy = 1;
        VdcBootReady sample = auto_ready;
        int can_sample = !quit && ticks >= VDC_READY_MIN_TICKS && !busy && !auto_cancelled &&
                         auto_status == VDC_AUTO_WAIT &&
#ifdef VDC_QUICK_API
                         !settings_editing &&
#endif
                         !cfg.values[VDC_ENABLE] && !hardware.owned && !brightness_mode;
        int poll_ready = vdc_ready_poll_due(ticks, &ready_ticks, can_sample);
        if (!can_sample) {
            if (auto_status == VDC_AUTO_WAIT)
                vdc_ready_reset(&auto_ready, VDC_READY_WAIT);
        } else if (poll_ready) {
            busy = 1;
        }
#endif
        ksceKernelUnlockMutex(lock, 1);
        if (quit)
            break;
#ifdef VDC_BOOT_READ_PROBE
        if (probe) {
#ifdef VDC_QUICK_API
            /* Resolve the identity even when a manual edit cancelled startup. */
            (void)resolve_readiness();
#endif
            VdcBootReadResult result;
            vdc_boot_read(read_saved_record, &result);
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            boot_read = result;
            busy = 0;
            ksceKernelUnlockMutex(lock, 1);
        }
#endif
#ifdef VDC_QUICK_API
        if (quick_run) {
            QuickResult qr = quick_apply(profile, &quick_current);
            if (!qr.touched && qr.status != VDC_QUICK_APPLIED && vdc_power_snapshot() != power_word)
                qr.status = VDC_QUICK_PENDING;
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            quick_status = qr.status;
            if (qr.status == VDC_QUICK_PENDING)
                quick_queued = 1;
            else
                quick_custom_available = qr.custom_available;
            if (qr.touched) {
                reason = qr.hardware_result;
                if (qr.hardware_result == VDC_LIVE_OK) {
                    cfg = qr.request;
                    cfg.values[VDC_STATUS] = cfg.values[VDC_ENABLE] ? VDC_APPLIED : VDC_DISABLED;
                    quick_revision = quick_revision == 0x7fff ? 1 : quick_revision + 1;
                } else {
                    cfg.values[VDC_ENABLE] = 0;
                    cfg.values[VDC_STATUS] =
                        qr.hardware_result == VDC_LIVE_FOREIGN ? VDC_UNSUPPORTED : VDC_HW_ERROR;
                    pending = hardware.owned != 0;
                }
            }
            busy = quick_running = 0;
            ksceKernelUnlockMutex(lock, 1);
        }
#endif
#ifdef VDC_BOOT_AUTO
        if (poll_ready) {
            int ready = sample_readiness(&sample);
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            auto_ready = sample;
            if (ready && vdc_power_snapshot() == power_word && !stop && !auto_cancelled &&
                !pending &&
#ifdef VDC_QUICK_API
                !settings_editing &&
#endif
                !brightness_pending && auto_status == VDC_AUTO_WAIT && !cfg.values[VDC_ENABLE] &&
                !hardware.owned && !brightness_mode) {
                auto_status = VDC_AUTO_CHECK;
                trial = 1;
            } else {
                busy = 0;
            }
            ksceKernelUnlockMutex(lock, 1);
        }
        if (trial) {
            VdcConfig boot_request;
            VdcSuiteRecord saved;
            VdcBootReadResult read_result;
            int have_read_result = 0;
            int detail = 0, rc = VDC_AUTO_WAIT;
            if (shell_pid_fn && shell_pid_fn() == sample.pid && vdc_panel_active()) {
                /* Read-only storage inspection now happens only after the
                 * shell/display gate. The boot transaction remains independent
                 * of Settings and retains the exact persistent guard. */
                vdc_boot_read(read_saved_record, &read_result);
                have_read_result = 1;
                int loaded = load_auto_record(&saved, 0);
                rc = loaded == VDC_READ_MISSING ? VDC_AUTO_OFF
                     : loaded < 0               ? VDC_AUTO_ERROR
                                                : vdc_auto_request(&saved, &boot_request);
                if (rc == VDC_AUTO_APPLY) {
                    /* Preserve the previous result if an earlier attempt is
                     * still blocked. Never automatically clear a failed guard. */
                    VdcSuiteRecord previous;
                    if (read_record_path(VDC_AUTO_GUARD, &previous) != VDC_READ_MISSING) {
                        rc = VDC_AUTO_BLOCKED;
                    } else if (!resolve_storage()) {
                        rc = VDC_AUTO_ERROR;
                    } else {
                        auto_report = (VdcAutoReport){VDC_AUTO_REPORT_MAGIC,
                                                      saved.sequence,
                                                      0,
                                                      0,
                                                      boot_request.values[VDC_PROFILE],
                                                      boot_request.values[VDC_TEMP],
                                                      0,
                                                      0};
                        report_auto(VDC_AUTO_PHASE_START, 0, VDC_AUTO_CHECK, 0);
                        rc = vdc_auto_begin(&auto_io, &saved, &detail);
                        report_auto(rc == VDC_AUTO_APPLY ? VDC_AUTO_PHASE_GUARD_OK
                                                         : VDC_AUTO_PHASE_GUARD_ERROR,
                                    detail, rc, 0);
                        if (rc == VDC_AUTO_APPLY && vdc_power_active() &&
                            (shell_pid_fn() != sample.pid || !vdc_panel_active()) &&
                            vdc_power_active()) {
                            /* No hardware has been touched. A successful
                             * guard release allows another readiness check. */
                            detail = vdc_auto_finish(&auto_io, &saved);
                            rc = detail == 0 ? VDC_AUTO_WAIT : VDC_AUTO_BLOCKED;
                            report_auto(VDC_AUTO_PHASE_ERROR, detail, rc, 0);
                        }
                    }
                }
            }
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            if (have_read_result)
                boot_read = read_result;
            if (rc == VDC_AUTO_WAIT)
                vdc_ready_reset(&auto_ready, VDC_READY_NO_VBLANK);
            auto_status = rc;
            if (rc == VDC_AUTO_APPLY) {
                cfg = boot_request;
                cfg.values[VDC_STATUS] = VDC_PENDING;
                inflight_saved = saved;
                inflight_request = boot_request;
                inflight_shell = sample.pid;
                auto_inflight = continue_auto = 1;
            } else
                busy = 0;
            ksceKernelUnlockMutex(lock, 1);
        }
        if (continue_auto) {
            uint32_t epoch = vdc_power_snapshot();
            int applied = VDC_LIVE_DEFERRED;
            if (VDC_POWER_PHASE(epoch) == VDC_POWER_ACTIVE) {
                if (shell_pid_fn() != inflight_shell) {
                    applied = VDC_LIVE_FOREIGN;
                } else if (vdc_panel_active()) {
                    report_auto(VDC_AUTO_PHASE_APPLY, 0, VDC_AUTO_APPLY, 0);
                    applied = vdc_live_hardware(&hardware, &inflight_request);
                    report_auto(VDC_AUTO_PHASE_HW_RESULT, applied, VDC_AUTO_APPLY,
                                applied == VDC_LIVE_OK);
                    if (applied == VDC_LIVE_OK && vdc_power_snapshot() == epoch) {
                        ksceKernelDelayThread(2000000);
                        if (vdc_power_snapshot() == epoch && shell_pid_fn() == inflight_shell &&
                            vdc_panel_active()) {
                            applied = vdc_live_hardware(&hardware, &inflight_request);
                            report_auto(VDC_AUTO_PHASE_RECHECK, applied, VDC_AUTO_APPLY,
                                        applied == VDC_LIVE_OK);
                        } else
                            applied = VDC_LIVE_DEFERRED;
                    }
                }
            }
            /* A power transition is not a hardware failure. Leave the durable
             * boot guard and RAM request in place, continue only after wake.
             * Actual I/O/foreign state failures still fail closed. */
            if ((applied == VDC_LIVE_OK || applied == VDC_LIVE_DEFERRED) &&
                (VDC_POWER_PHASE(epoch) != VDC_POWER_ACTIVE || vdc_power_snapshot() != epoch)) {
                if (ksceKernelLockMutex(lock, 1, 0) < 0)
                    return -1;
                cfg.values[VDC_STATUS] = VDC_PENDING;
                busy = 0;
                ksceKernelUnlockMutex(lock, 1);
                ksceKernelDelayThread(50000);
                continue;
            }
            int cleared = -1;
            if (applied == VDC_LIVE_OK) {
                report_auto(VDC_AUTO_PHASE_CLEAR, 0, VDC_AUTO_APPLY, 1);
                cleared = vdc_auto_finish(&auto_io, &inflight_saved);
                /* Once clearing has been attempted, do not replay this
                 * boot transaction: the marker may already be removed even
                 * if readback was interrupted. The normal resume path will
                 * preserve the applied RAM profile instead. */
            }
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            auto_inflight = 0;
            reason = applied;
            if (applied != VDC_LIVE_OK) {
                cfg.values[VDC_ENABLE] = 0;
                pending = hardware.owned != 0;
                cfg.values[VDC_STATUS] =
                    applied == VDC_LIVE_FOREIGN ? VDC_UNSUPPORTED : VDC_HW_ERROR;
                auto_status = VDC_AUTO_ERROR;
            } else {
                cfg.values[VDC_STATUS] = VDC_APPLIED;
                auto_status = cleared == 0 ? VDC_AUTO_DONE : VDC_AUTO_BLOCKED;
            }
            int final_status = auto_status;
            busy = 0;
            ksceKernelUnlockMutex(lock, 1);
            report_auto(final_status == VDC_AUTO_DONE ? VDC_AUTO_PHASE_DONE : VDC_AUTO_PHASE_ERROR,
                        applied != VDC_LIVE_OK ? applied : cleared, final_status,
                        applied == VDC_LIVE_OK);
        }
#endif
#ifdef VDC_SUITE
        if ((run || b_run) && !vdc_panel_active()) {
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            pending |= run;
            brightness_pending |= b_run;
            busy = 0;
            ksceKernelUnlockMutex(lock, 1);
            ksceKernelDelayThread(250000);
            continue;
        }
#endif
        if (run) {
            int rc = vdc_live_hardware(&hardware, &request);
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            busy = 0;
#ifdef VDC_SUITE
            if (b_run)
                busy = 1;
#endif
            reason = rc;
#ifdef VDC_SUITE
            if (rc == VDC_LIVE_DEFERRED) {
                pending = 1;
                cfg.values[VDC_STATUS] = VDC_PENDING;
            } else
#endif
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
#ifdef VDC_SUITE
        if (b_run) {
            int rc = vdc_brightness_apply(b_request);
            if (ksceKernelLockMutex(lock, 1, 0) < 0)
                return -1;
            busy = 0;
            if (rc == VDC_BRIGHTNESS_DEFERRED) {
                brightness_pending = 1;
                brightness_status = VDC_PENDING;
            } else if (!brightness_pending) {
                brightness_status = rc;
                if (rc != VDC_APPLIED && rc != VDC_DISABLED)
                    brightness_mode = 0;
            }
            ksceKernelUnlockMutex(lock, 1);
        }
#endif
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
#ifdef VDC_SUITE
    busy = 1;
#endif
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
    if (busy || pending || hardware.owned ||
        cfg.values[VDC_ENABLE]
#ifdef VDC_SUITE
        /* A resident system-event hook is never removed during runtime:
         * reboot to uninstall, avoiding a live trampoline/unload race. */
        || vdc_power_installed()
#endif
#ifdef VDC_QUICK_API
        || quick_queued || quick_running || settings_editing
#endif
#ifdef VDC_SUITE
        || brightness_pending || vdc_brightness_owned() || brightness_mode
#endif
    ) {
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
