#include <assert.h>
#include <stdio.h>
#include "suite_store.h"
#include "user_persist.h"

static VdcConfig live;
static VdcSuiteRecord disk;
static int saved_count, locked, hardware_calls, brightness;

int sceKernelCreateMutex(const char *n, unsigned a, int c, const void *o) {
    (void)n;
    (void)a;
    (void)c;
    (void)o;
    return 1;
}

int sceKernelDeleteMutex(int id) {
    (void)id;
    return 0;
}

int sceKernelLockMutex(int id, int count, void *timeout) {
    (void)id;
    (void)count;
    (void)timeout;
    assert(!locked);
    locked = 1;
    return 0;
}

int sceKernelUnlockMutex(int id, int count) {
    (void)id;
    (void)count;
    assert(locked);
    locked = 0;
    return 0;
}

int sceKernelDelayThread(unsigned delay) {
    (void)delay;
    return 0;
}

int sceIoOpen(const char *name, int flags, int mode) {
    (void)name;
    (void)flags;
    (void)mode;
    return -1;
}

int sceIoWrite(int fd, const void *data, unsigned len) {
    (void)fd;
    (void)data;
    (void)len;
    return -1;
}

int sceIoClose(int fd) {
    (void)fd;
    return 0;
}

int vdc_store_load(VdcSuiteRecord *r, int *slot, int strict) {
    (void)strict;
    *r = disk;
    *slot = 0;
    return 0;
}

int vdc_store_save(VdcSuiteRecord *r, int *slot) {
    assert(vdc_suite_record_valid(r));
    disk = *r;
    *slot = 1 - *slot;
    saved_count++;
    return 0;
}

int vdc_store_migrate(VdcConfig *cfg) {
    (void)cfg;
    return -1;
}

int vdcGet(int key) {
    if (key == VDC_BRIGHTNESS_STATUS)
        return VDC_VALUE_BIAS + (brightness ? VDC_APPLIED : VDC_DISABLED);
    if (key == VDC_BRIGHTNESS_MODE)
        return VDC_VALUE_BIAS + brightness;
    if (key >= 0 && key < VDC_KEY_COUNT)
        return VDC_VALUE_BIAS + live.values[key];
    return -1;
}

int vdcSet(int key, int value) {
    if (key == VDC_BRIGHTNESS_MODE) {
        brightness = value;
        hardware_calls++;
        return 0;
    }
    int previous = live.values[VDC_ENABLE];
    if (vdc_set_value(&live, key, value) < 0)
        return -1;
    if (key == VDC_ENABLE || previous || live.values[VDC_ENABLE])
        hardware_calls++;
    live.values[VDC_STATUS] = live.values[VDC_ENABLE] ? VDC_APPLIED : VDC_DISABLED;
    return 0;
}

int main(void) {
    VdcSuitePrefs p;
    VdcConfig cfg;
    vdc_suite_defaults(&p);
    vdc_defaults(&cfg);
    vdc_defaults(&live);
    p.auto_boot = 1;
    p.night_mode = VDC_NIGHT_SOLAR;
    p.brightness = VDC_BRIGHTNESS_LCD_CURVE;
    assert(vdc_set_value(&cfg, VDC_PROFILE, VDC_COOL) == 0);
    assert(vdc_set_value(&cfg, VDC_ENABLE, 1) == 0);
    vdc_suite_record_make(&disk, 25, &cfg, &p);
    assert(vdc_user_init() == 0 && vdc_user_restore() == 0);
    assert(!hardware_calls && !saved_count); /* even with old consent */
    assert(vdc_user_get(VDC_TEMP) == VDC_VALUE_BIAS + 8500);
    assert(vdc_user_get(VDC_ENABLE) == VDC_VALUE_BIAS);
    assert(vdc_user_get(VDC_BRIGHTNESS_MODE) == VDC_VALUE_BIAS);
    assert(vdc_user_get(VDC_SAVED_BRIGHTNESS) == VDC_VALUE_BIAS + VDC_BRIGHTNESS_LCD_CURVE);
    assert(vdc_user_set(VDC_AUTO_BOOT, VDC_BOOT_ACCEPT_AND_ENABLE) == 0);
    assert(!hardware_calls && !saved_count); /* no boot activation endpoint */
    assert(vdc_user_set(VDC_ENABLE, 1) == 0);
    assert(hardware_calls == 1 && live.values[VDC_ENABLE] == 1);
    assert(!disk.prefs.auto_boot && !disk.cfg.values[VDC_ENABLE]);
    assert(disk.prefs.night_mode == VDC_NIGHT_SOLAR); /* dormant preference preserved */
    assert(vdc_user_set(VDC_TEMP, 4000) == 0);
    assert(disk.cfg.values[VDC_TEMP] == 4000);
    int before = hardware_calls;
    assert(vdc_user_set(VDC_SAVED_BRIGHTNESS, VDC_BRIGHTNESS_DIM) == 0);
    assert(hardware_calls == before && brightness == 0 &&
           disk.prefs.brightness == VDC_BRIGHTNESS_DIM);
    assert(vdc_user_set(VDC_SAVED_BRIGHTNESS, 3) == 0);
    assert(hardware_calls == before + 1 && brightness == VDC_BRIGHTNESS_DIM);
    vdc_user_fini();
    vdc_defaults(&live);
    brightness = 0;
    before = hardware_calls;
    assert(vdc_user_init() == 0 && vdc_user_restore() == 0);
    assert(hardware_calls == before && !brightness && !live.values[VDC_ENABLE]);
    assert(vdc_user_get(VDC_TEMP) == VDC_VALUE_BIAS + 4000);
    assert(vdc_user_get(VDC_SAVED_BRIGHTNESS) == VDC_VALUE_BIAS + VDC_BRIGHTNESS_DIM);
    vdc_user_fini();
    puts(
        "PASS: manual restore preserves values, ignores old boot consent, no automatic hardware requests, explicit brightness reapply");
    return 0;
}
