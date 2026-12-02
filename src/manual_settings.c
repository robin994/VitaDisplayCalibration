/* Settings-side storage. The optional startup worker owns automatic hardware activation. */
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include "suite_store.h"
#include "user_persist.h"
#ifdef VDC_QUICK_API
#include "quick_profile.h"
#endif
#ifdef VDC_BOOT_AUTO
#include "boot_auto.h"
#endif

static SceUID mutex = -1;
static int loaded, slot = -1, status;
static uint32_t sequence;
static VdcSuitePrefs prefs;
#ifdef VDC_BOOT_AUTO
static VdcConfig saved_preview;
static int preview_pending;
#endif

static void log_state(const char *event, int rc) {
    char line[128];
    int n = sceClibSnprintf(line, sizeof(line), "VDC manual %s %d\n", event, rc);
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

static int persist(void) {
    VdcConfig cfg;
    VdcSuiteRecord r;
    if (snapshot(&cfg) < 0)
        return -1;
    prefs.auto_boot = 0;
#ifdef VDC_QUICK_API
    /* The quick selector may have saved a newer revision while Settings was
     * suspended. Re-read the slots under the shared edit gate. */
    VdcSuiteRecord latest;
    int latest_slot;
    int loaded_record = vdc_store_load(&latest, &latest_slot, 1);
    if (loaded_record < 0)
        return -1;
    if (loaded_record == 0) {
        sequence = latest.sequence;
        slot = latest_slot;
    }
#endif
    vdc_suite_record_make(&r, sequence + 1, &cfg, &prefs);
    int rc = vdc_store_save(&r, &slot);
    if (rc == 0) {
        sequence = r.sequence;
#ifdef VDC_QUICK_API
        if (r.cfg.values[VDC_PROFILE] == VDC_CUSTOM && vdc_store_custom_save(&r) < 0)
            log_state("custom_backup_error", -1);
#endif
    }
    log_state("save", rc);
    return rc;
}

int vdc_user_init(void) {
    loaded = 0;
#ifdef VDC_BOOT_AUTO
    preview_pending = 0;
#endif
    slot = -1;
    status = 0;
    sequence = 0;
    vdc_suite_defaults(&prefs);
    mutex = sceKernelCreateMutex("VdcManualSave", 0, 0, 0);
    return mutex < 0 ? mutex : 0;
}

void vdc_user_fini(void) {
#ifdef VDC_QUICK_API
    (void)vdcSet(VDC_QUICK_EDIT_END, 1);
#endif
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
        vdc_defaults(&saved);
        int result = vdc_store_load(&r, &slot, 0);
        if (result == 0) {
            prefs = r.prefs;
            saved = r.cfg;
            sequence = r.sequence;
            status = 2;
        } else if (vdc_store_migrate(&saved) == 0) {
            status = 2;
        }
        if (result < 0)
            status = 3;
        /* Keep dormant Night Shift preferences but never honor old boot consent. */
        prefs.auto_boot = 0;
        rc = snapshot(&current);
#ifdef VDC_BOOT_AUTO
        /* Opening Settings before startup finishes is read-only. Expose saved
         * parameters without writing into the worker's transaction. Actual
         * edits first cancel the waiting worker and then restore the preview. */
        if (rc == 0 && !current.values[VDC_ENABLE]) {
            saved_preview = saved;
            preview_pending = 1;
        }
#else
        if (rc == 0 && !current.values[VDC_ENABLE] && current.values[VDC_STATUS] == VDC_DISABLED) {
            /* Setting parameter values on the disabled kernel does not enqueue
             * a hardware transaction. Never restore ENABLE or brightness here. */
            if (current.values[VDC_PROFILE] != saved.values[VDC_PROFILE])
                rc = vdcSet(VDC_PROFILE, saved.values[VDC_PROFILE]);
            for (int k = 0; rc == 0 && k < VDC_KEY_COUNT; k++) {
                if (k == VDC_ENABLE || k == VDC_PROFILE || k == VDC_STATUS || k == VDC_INVERT)
                    continue;
                if (vdcGet(k) != VDC_VALUE_BIAS + saved.values[k])
                    rc = vdcSet(k, saved.values[k]);
            }
        }
#endif
        if (rc == 0)
            loaded = 1;
        log_state("restore", rc);
    }
    sceKernelUnlockMutex(mutex, 1);
    return rc;
}

int vdc_user_get(int key) {
#ifdef VDC_BOOT_AUTO
    if (key >= 0 && key < VDC_KEY_COUNT && key != VDC_ENABLE && key != VDC_STATUS &&
        key != VDC_INVERT) {
        if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
            return -1;
        if (preview_pending && (
#ifdef VDC_QUICK_API
                                   vdcGet(VDC_QUICK_REVISION) > VDC_VALUE_BIAS ||
#endif
                                   vdcGet(VDC_ENABLE) == VDC_VALUE_BIAS + 1 ||
                                   vdcGet(VDC_AUTO_STATUS) == VDC_VALUE_BIAS + VDC_AUTO_DONE))
            preview_pending = 0;
        int v = preview_pending ? VDC_VALUE_BIAS + saved_preview.values[key] : vdcGet(key);
        sceKernelUnlockMutex(mutex, 1);
        return v;
    }
#endif
    if (key == VDC_DIAG_SAVE_KEY || key == VDC_SAVED_BRIGHTNESS) {
        if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
            return -1;
        int v = key == VDC_DIAG_SAVE_KEY ? status : prefs.brightness;
        sceKernelUnlockMutex(mutex, 1);
        return VDC_VALUE_BIAS + v;
    }
    return vdcGet(key);
}

int vdc_user_set(int key, int value) {
    if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
        return -1;
    int rc = 0, save = 0;
#ifdef VDC_BOOT_AUTO
    if (key == VDC_STATUS || key == VDC_BRIGHTNESS_STATUS || key == VDC_AUTO_STATUS ||
        key == VDC_AUTO_READY_STATUS || key == VDC_BOOT_READ_STATUS ||
        (key == VDC_DIAG_SAVE_KEY && value != 1)) {
        sceKernelUnlockMutex(mutex, 1);
        return 0;
    }
    if (loaded) {
#ifdef VDC_QUICK_API
        if (vdcSet(VDC_QUICK_EDIT_BEGIN, 1) < 0) {
            status = 3;
            log_state("quick_edit_busy", -1);
            sceKernelUnlockMutex(mutex, 1);
            return 0;
        }
        if (vdcGet(VDC_QUICK_REVISION) > VDC_VALUE_BIAS)
            preview_pending = 0;
#endif
        rc = vdcSet(VDC_AUTO_CANCEL, 1);
        if (rc == 0 && preview_pending) {
            if (vdcGet(VDC_ENABLE) != VDC_VALUE_BIAS + 1) {
                if (vdcGet(VDC_PROFILE) != VDC_VALUE_BIAS + saved_preview.values[VDC_PROFILE])
                    rc = vdcSet(VDC_PROFILE, saved_preview.values[VDC_PROFILE]);
                for (int k = 0; rc == 0 && k < VDC_KEY_COUNT; k++) {
                    if (k == VDC_ENABLE || k == VDC_PROFILE || k == VDC_STATUS || k == VDC_INVERT)
                        continue;
                    if (vdcGet(k) != VDC_VALUE_BIAS + saved_preview.values[k])
                        rc = vdcSet(k, saved_preview.values[k]);
                }
            }
            if (rc == 0)
                preview_pending = 0;
        }
    }
    if (rc < 0) {
        status = 3;
        log_state("auto_edit_busy", rc);
#ifdef VDC_QUICK_API
        if (loaded)
            (void)vdcSet(VDC_QUICK_EDIT_END, 1);
#endif
        sceKernelUnlockMutex(mutex, 1);
        return 0;
    }
#endif
    if (!loaded)
        rc = -1;
    else if (key == VDC_BRIGHTNESS_MODE || key == VDC_SAVED_BRIGHTNESS) {
        int apply = key == VDC_BRIGHTNESS_MODE || value == 3;
        if (key == VDC_SAVED_BRIGHTNESS && value == 3)
            value = prefs.brightness;
        if (value < 0 || value > VDC_BRIGHTNESS_LCD_CURVE)
            rc = -1;
        else {
            /* A saved preference is only a request, not proof of hardware
             * support. The live status is shown separately. */
            if (apply)
                rc = vdcSet(VDC_BRIGHTNESS_MODE, value);
            if (rc == 0) {
                prefs.brightness = value;
                save = 1;
            }
        }
    } else if (key == VDC_DIAG_SAVE_KEY) {
        if (value == 1)
            save = 1;
        else if (value < 0 || value > 3)
            rc = -1;
    } else if (key == VDC_STATUS || key == VDC_BRIGHTNESS_STATUS) {
        /* Read-only native list. */
    } else if (key == VDC_ENABLE && value >= 0 && value <= 3) {
        rc = vdcSet(key, value == 1 || value == 3);
        save = rc == 0;
    } else if (key >= 0 && key < VDC_KEY_COUNT && key != VDC_INVERT &&
               vdc_validate_value(key, value)) {
#ifdef VDC_QUICK_API
        if (key == VDC_PROFILE && value != VDC_CUSTOM &&
            vdcGet(VDC_PROFILE) == VDC_VALUE_BIAS + VDC_CUSTOM) {
            VdcConfig current;
            VdcSuiteRecord backup, latest;
            int latest_slot;
            if (snapshot(&current) < 0)
                rc = -1;
            else {
                int result = vdc_store_load(&latest, &latest_slot, 1);
                if (result < 0)
                    rc = -1;
                else {
                    vdc_suite_record_make(&backup, (result == 0 ? latest.sequence : sequence) + 1,
                                          &current, &prefs);
                    rc = vdc_store_custom_save(&backup);
                }
            }
        }
#endif
        if (rc == 0)
            rc = vdcSet(key, value);
#ifdef VDC_BOOT_AUTO
        /* Selecting/changing a non-original color profile is sufficient to
         * use it. The enable control is only a temporary override. */
        if (rc == 0 && vdcGet(VDC_PROFILE) > VDC_VALUE_BIAS + VDC_ORIGINAL &&
            vdcGet(VDC_ENABLE) == VDC_VALUE_BIAS)
            rc = vdcSet(VDC_ENABLE, 1);
#endif
        save = rc == 0;
    } else
        rc = -1;
    if (save && rc == 0)
        rc = persist();
    if (save || rc < 0)
        status = rc == 0 ? 2 : 3;
    if (rc < 0)
        log_state("set_error", rc);
#ifdef VDC_QUICK_API
    if (loaded)
        (void)vdcSet(VDC_QUICK_EDIT_END, 1);
#endif
    sceKernelUnlockMutex(mutex, 1);
    /* Do not turn storage errors into a fatal native Settings registry error. */
    return 0;
}
