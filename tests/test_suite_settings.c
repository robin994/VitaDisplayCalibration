#include <assert.h>
#include <stdio.h>
#include "suite_store.h"
#include "user_persist.h"

static VdcConfig live;
static VdcSuiteRecord disk;
static int touched, committed, saved_count, guard, locked;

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

int vdc_guard_present(void) {
    return guard;
}

int vdc_guard_create(uint32_t token) {
    (void)token;
    assert(!guard);
    guard = 1;
    return 0;
}

int vdc_guard_clear(uint32_t token) {
    (void)token;
    guard = 0;
    return 0;
}

int vdc_guard_reset(void) {
    guard = 0;
    return 0;
}

int vdcGet(int key) {
    if (key == VDC_BOOT_COMMITTED)
        return VDC_VALUE_BIAS + committed;
    if (key == VDC_BOOT_STATUS || key == VDC_BRIGHTNESS_STATUS || key == VDC_BRIGHTNESS_MODE)
        return VDC_VALUE_BIAS;
    if (key == VDC_EFFECTIVE_TEMP)
        return VDC_VALUE_BIAS + live.values[VDC_TEMP];
    if (key >= 0 && key < VDC_KEY_COUNT)
        return VDC_VALUE_BIAS + live.values[key];
    return -1;
}

int vdcSet(int key, int value) {
    if (key == VDC_BOOT_USER_TOUCH) {
        touched++;
        return 0;
    }
    if (vdc_set_value(&live, key, value) < 0)
        return -1;
    touched++;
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
    assert(vdc_set_value(&cfg, VDC_PROFILE, VDC_COOL) == 0);
    assert(vdc_set_value(&cfg, VDC_ENABLE, 1) == 0);
    vdc_suite_record_make(&disk, 25, &cfg, &p);
    assert(vdc_user_init() == 0 && vdc_user_restore() == 0);
    assert(!touched && !saved_count); /* early Settings open is read-only */
    assert(vdc_user_get(VDC_TEMP) == VDC_VALUE_BIAS + 8500);
    assert(vdc_user_get(VDC_ENABLE) == VDC_VALUE_BIAS);
    assert(vdc_user_get(VDC_AUTO_BOOT) == VDC_VALUE_BIAS + VDC_BOOT_ACCEPT_AND_ENABLE);
    /* The authorized Shell commits, and the menu now reflects real RAM. */
    live = cfg;
    live.values[VDC_STATUS] = VDC_APPLIED;
    committed = 1;
    assert(vdc_user_get(VDC_ENABLE) == VDC_VALUE_BIAS + 1);
    assert(vdc_user_get(VDC_TEMP) == VDC_VALUE_BIAS + 8500);
    assert(vdc_user_set(VDC_AUTO_BOOT, 0) == 0);
    assert(!disk.prefs.auto_boot && !disk.cfg.values[VDC_ENABLE] && guard);
    assert(vdc_user_set(VDC_AUTO_BOOT, 1) == 0); /* old, non-consenting option */
    assert(!disk.prefs.auto_boot && guard);
    assert(vdc_user_set(VDC_AUTO_BOOT, VDC_BOOT_ACCEPT_AND_ENABLE) == 0);
    assert(disk.prefs.auto_boot && disk.cfg.values[VDC_ENABLE] && !guard);
    assert(vdc_user_set(VDC_TEMP, 4000) == 0);
    assert(disk.prefs.auto_boot && disk.cfg.values[VDC_ENABLE] &&
           disk.cfg.values[VDC_TEMP] == 4000);
    assert(vdc_user_set(VDC_ENABLE, 0) == 0);
    assert(disk.prefs.auto_boot && !disk.cfg.values[VDC_ENABLE]);
    vdc_user_fini();
    puts(
        "PASS: Settings preview preserves startup, explicit consent persists enable, manual changes retain consent, disable persists");
    return 0;
}
