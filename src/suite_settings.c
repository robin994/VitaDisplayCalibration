#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include "suite_store.h"
#include "user_persist.h"

static SceUID mutex = -1;
static int loaded, slot = -1, status, consent_required;
static uint32_t sequence;
static VdcSuitePrefs prefs;
static VdcConfig preview;
static int preview_pending;

static void log_state(const char *event, int rc) {
    char line[128];
    int n = sceClibSnprintf(line, sizeof(line), "VDC suite %s %d\n", event, rc);
    if (n <= 0 || n >= (int)sizeof(line))
        return;
    SceUID fd =
        sceIoOpen("ux0:data/vdc-diagnostic.log", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd >= 0) {
        sceIoWrite(fd, line, n);
        sceIoClose(fd);
    }
}

static int snapshot(VdcConfig *cfg) {
    for (int k = 0; k < VDC_KEY_COUNT; k++) {
        int v = vdcGet(k);
        if (v < 0)
            return v;
        cfg->values[k] = v - VDC_VALUE_BIAS;
    }
    return vdc_config_valid(cfg) ? 0 : -1;
}

static int restore_parameters(const VdcConfig *saved) {
    int rc = 0;
    if (vdcGet(VDC_PROFILE) != VDC_VALUE_BIAS + saved->values[VDC_PROFILE])
        rc = vdcSet(VDC_PROFILE, saved->values[VDC_PROFILE]);
    for (int k = 0; rc == 0 && k < VDC_KEY_COUNT; k++) {
        if (k == VDC_ENABLE || k == VDC_PROFILE || k == VDC_STATUS || k == VDC_INVERT)
            continue;
        if (vdcGet(k) != VDC_VALUE_BIAS + saved->values[k])
            rc = vdcSet(k, saved->values[k]);
    }
    return rc;
}

static int persist(void) {
    VdcConfig cfg;
    VdcSuiteRecord r;
    if (snapshot(&cfg) < 0)
        return -1;
    /* Never commit an unverified new matrix as an automatic startup target.
     * Wait briefly in user mode, not inside a kernel syscall. */
    if (prefs.auto_boot && cfg.values[VDC_ENABLE]) {
        for (int i = 0; i < 20 && cfg.values[VDC_STATUS] == VDC_PENDING; i++) {
            sceKernelDelayThread(25000);
            if (snapshot(&cfg) < 0)
                return -1;
        }
        if (cfg.values[VDC_STATUS] != VDC_APPLIED) {
            if (vdc_guard_present() == 0)
                (void)vdc_guard_create(0);
            prefs.auto_boot = 0;
            consent_required = 1;
            log_state("boot_target_unverified", cfg.values[VDC_STATUS]);
        }
    }
    vdc_suite_record_make(&r, sequence + 1, &cfg, &prefs);
    int rc = vdc_store_save(&r, &slot);
    if (rc == 0)
        sequence = r.sequence;
    status = rc == 0 ? 2 : 3;
    log_state("save", rc);
    return rc;
}

int vdc_user_init(void) {
    mutex = sceKernelCreateMutex("VdcSuiteSave", 0, 0, 0);
    return mutex < 0 ? mutex : 0;
}

void vdc_user_fini(void) {
    if (mutex >= 0)
        sceKernelDeleteMutex(mutex);
    mutex = -1;
}

int vdc_user_restore(void) {
    if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
        return -1;
    int rc = 0;
    if (!loaded) {
        VdcSuiteRecord r;
        VdcConfig saved, current;
        vdc_suite_defaults(&prefs);
        vdc_defaults(&saved);
        int result = vdc_store_load(&r, &slot, 0);
        if (result == 0) {
            prefs = r.prefs;
            saved = r.cfg;
            sequence = r.sequence;
            status = 2;
        } else if (vdc_store_migrate(&saved) == 0)
            status = 2;
        if (result < 0) {
            prefs.auto_boot = 0;
            status = 3;
        }
        rc = snapshot(&current);
        /* Opening Settings must not cancel an authorized Shell boot restore.
         * Show saved parameters from a local preview until commit or a real
         * user edit. Only the latter takes ownership away from Shell. */
        int committed = vdcGet(VDC_BOOT_COMMITTED) - VDC_VALUE_BIAS;
        if (rc == 0 && !current.values[VDC_ENABLE] && current.values[VDC_STATUS] != VDC_PENDING &&
            committed == 0) {
            if (prefs.auto_boot && (saved.values[VDC_ENABLE] || prefs.brightness)) {
                preview = saved;
                preview_pending = 1;
                log_state("boot_preview", 1);
            } else {
                rc = vdcSet(VDC_BOOT_USER_TOUCH, 1);
                if (rc == 0 && vdcGet(VDC_BOOT_COMMITTED) == VDC_VALUE_BIAS)
                    rc = restore_parameters(&saved);
            }
        }
        if (rc == 0)
            loaded = 1;
        log_state("restore", rc);
    }
    sceKernelUnlockMutex(mutex, 1);
    return rc;
}

int vdc_user_get(int key) {
    if (key >= 0 && key < VDC_KEY_COUNT && key != VDC_ENABLE && key != VDC_STATUS &&
        key != VDC_INVERT) {
        if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
            return -1;
        if (preview_pending && vdcGet(VDC_BOOT_COMMITTED) == VDC_VALUE_BIAS + 1)
            preview_pending = 0;
        int v = preview_pending ? VDC_VALUE_BIAS + preview.values[key] : vdcGet(key);
        sceKernelUnlockMutex(mutex, 1);
        return v;
    }
    if (key == VDC_EFFECTIVE_TEMP) {
        int t = vdcGet(key);
        return t < 0 ? t : VDC_VALUE_BIAS + ((t - VDC_VALUE_BIAS + 125) / 250) * 250;
    }
    if (key == VDC_BOOT_STATUS && consent_required)
        return VDC_VALUE_BIAS + VDC_BOOT_NEEDS_CONSENT;
    if (key == VDC_BOOT_STATUS || key == VDC_BRIGHTNESS_STATUS || key == VDC_BRIGHTNESS_MODE)
        return vdcGet(key);
    if (key != VDC_DIAG_SAVE_KEY && key != VDC_BOOT_CONSENT &&
        (key < VDC_AUTO_BOOT || key > VDC_LONGITUDE))
        return vdcGet(key);
    if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
        return -1;
    int v = key == VDC_DIAG_SAVE_KEY  ? status
            : key == VDC_BOOT_CONSENT ? 0
            : key == VDC_AUTO_BOOT    ? (prefs.auto_boot ? VDC_BOOT_ACCEPT_AND_ENABLE : 0)
                                      : vdc_suite_get(&prefs, key);
    sceKernelUnlockMutex(mutex, 1);
    return VDC_VALUE_BIAS + v;
}

int vdc_user_set(int key, int value) {
    if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
        return -1;
    int rc = 0, save = 0, clear_guard = 0;
    VdcSuitePrefs previous = prefs;
    int editable = key != VDC_BOOT_STATUS && key != VDC_BRIGHTNESS_STATUS &&
                   key != VDC_EFFECTIVE_TEMP && key != VDC_STATUS;
    if (loaded && editable) {
        rc = vdcSet(VDC_BOOT_USER_TOUCH, 1);
        if (rc == 0 && preview_pending) {
            if (vdcGet(VDC_BOOT_COMMITTED) == VDC_VALUE_BIAS)
                rc = restore_parameters(&preview);
            if (rc == 0)
                preview_pending = 0;
        }
    }
    if (rc < 0) {
        status = 3;
        log_state("manual_restore_error", rc);
    } else if (!loaded)
        rc = -1;
    else if (key == VDC_AUTO_BOOT) {
        if (value == 0) {
            /* Inhibit the old on-disk consent before attempting a new save. */
            int existing = vdc_guard_present();
            if (existing == 0 && vdc_guard_create(0) < 0) {
                status = 3;
                rc = -1;
            } else if (existing < 0) {
                status = 3;
                rc = -1;
            }
            prefs.auto_boot = 0;
            consent_required = 0;
            save = 1;
        } else if (value == VDC_BOOT_ACCEPT_AND_ENABLE) {
            int boot = vdcGet(VDC_BOOT_STATUS) - VDC_VALUE_BIAS;
            int color = vdcGet(VDC_STATUS) - VDC_VALUE_BIAS;
            int b = vdcGet(VDC_BRIGHTNESS_STATUS) - VDC_VALUE_BIAS;
            /* The action itself expressly accepts the warning. Wait only
             * briefly for a requested hardware change to settle. A failed
             * brightness test must never become an automatic brightness target. */
            for (int i = 0; i < 20 && (color == VDC_PENDING || b == VDC_PENDING); i++) {
                sceKernelDelayThread(25000);
                color = vdcGet(VDC_STATUS) - VDC_VALUE_BIAS;
                b = vdcGet(VDC_BRIGHTNESS_STATUS) - VDC_VALUE_BIAS;
            }
            if (boot == VDC_BOOT_WAITING || color < 0 || b < 0 || color == VDC_PENDING ||
                b == VDC_PENDING || (color != VDC_APPLIED && b != VDC_APPLIED) ||
                color >= VDC_UNSUPPORTED) {
                log_state("boot_consent_required", color);
                status = 3;
                consent_required = 1;
            } else {
                prefs.brightness =
                    b == VDC_APPLIED ? vdcGet(VDC_BRIGHTNESS_MODE) - VDC_VALUE_BIAS : 0;
                prefs.auto_boot = 1;
                consent_required = 0;
                save = 1;
                clear_guard = 1;
                log_state("boot_consent_accepted", 1);
            }
        } else {
            consent_required = 1;
            rc = -1;
        }
    } else if (key == VDC_BRIGHTNESS_MODE) {
        if (vdc_suite_set(&prefs, key, value) < 0)
            rc = -1;
        else {
            /* New, untested panel settings must not inherit boot consent. */
            if (previous.auto_boot && vdc_guard_present() == 0 && vdc_guard_create(0) < 0) {
                prefs = previous;
                status = 3;
                rc = -1;
            } else {
                prefs.auto_boot = 0;
                rc = vdcSet(key, value);
                save = rc == 0;
            }
        }
    } else if (key == VDC_DIAG_SAVE_KEY) {
        if (value == 1)
            save = 1;
        else if (value < 0 || value > 3)
            rc = -1;
    } else if (key == VDC_BOOT_STATUS || key == VDC_BRIGHTNESS_STATUS ||
               key == VDC_EFFECTIVE_TEMP || key == VDC_STATUS) {
        /* Native list rows are informational, not hardware setters. */
    } else if (key >= VDC_NIGHT_MODE && key <= VDC_LONGITUDE) {
        rc = vdc_suite_set(&prefs, key, value);
        save = rc == 0;
    } else if (key == VDC_ENABLE) {
        if (value >= 0 && value <= 3) {
            rc = vdcSet(key, value == 1 || value == 3);
            save = rc == 0;
        } else
            rc = -1;
    } else if (key >= 0 && key < VDC_KEY_COUNT && key != VDC_INVERT &&
               vdc_validate_value(key, value)) {
        rc = vdcSet(key, value);
        save = rc == 0;
    } else
        rc = -1;
    if (rc < 0 && !save)
        prefs = previous;
    if (save) {
        if (persist() < 0) {
            if (prefs.auto_boot && vdc_guard_present() == 0)
                (void)vdc_guard_create(0);
            prefs.auto_boot = 0;
            status = 3;
        } else if (clear_guard && prefs.auto_boot && vdc_guard_reset() < 0) {
            prefs.auto_boot = 0;
            (void)persist();
            status = 3;
            consent_required = 1;
        }
    }
    sceKernelUnlockMutex(mutex, 1);
    /* Storage errors are exposed in Save status and logs; do not make
     * native Settings treat an I/O failure as a fatal registry error. */
    return 0;
}
