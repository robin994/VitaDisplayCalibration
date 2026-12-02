#include <assert.h>
#include <stdio.h>
#include "suite_store.h"
#include "boot_auto.h"
#include "quick_profile.h"
#include "user_persist.h"

static VdcConfig live;
static VdcSuiteRecord disk;
static int saved_count, locked, hardware_calls, brightness;
static int auto_state, cancels, edit_gate, quick_revision, custom_saves, quick_busy;
static VdcSuiteRecord custom;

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
    assert(edit_gate && vdc_suite_record_valid(r));
    disk = *r;
    *slot = 1 - *slot;
    saved_count++;
    return 0;
}

int vdc_store_migrate(VdcConfig *cfg) {
    (void)cfg;
    return -1;
}

int vdc_store_custom_save(const VdcSuiteRecord *r) {
    assert(edit_gate && vdc_suite_record_valid(r) && r->cfg.values[VDC_PROFILE] == VDC_CUSTOM);
    custom = *r;
    custom_saves++;
    return 0;
}

int vdcGet(int key) {
    if (key == VDC_AUTO_STATUS)
        return VDC_VALUE_BIAS + auto_state;
    if (key == VDC_QUICK_REVISION)
        return VDC_VALUE_BIAS + quick_revision;
    if (key == VDC_BRIGHTNESS_STATUS)
        return VDC_VALUE_BIAS + (brightness ? VDC_APPLIED : VDC_DISABLED);
    if (key == VDC_BRIGHTNESS_MODE)
        return VDC_VALUE_BIAS + brightness;
    if (key >= 0 && key < VDC_KEY_COUNT)
        return VDC_VALUE_BIAS + live.values[key];
    return -1;
}

int vdcSet(int key, int value) {
    if (key == VDC_QUICK_EDIT_BEGIN) {
        assert(value == 1);
        if (quick_busy || edit_gate || auto_state == VDC_AUTO_CHECK || auto_state == VDC_AUTO_APPLY)
            return -1;
        edit_gate = 1;
        return 0;
    }
    if (key == VDC_QUICK_EDIT_END) {
        edit_gate = 0;
        return 0;
    }
    if (key == VDC_AUTO_CANCEL) {
        assert(edit_gate && value == 1);
        cancels++;
        if (auto_state == VDC_AUTO_WAIT)
            auto_state = VDC_AUTO_SKIPPED;
        return 0;
    }
    assert(edit_gate);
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
    VdcConfig saved, request;
    vdc_suite_defaults(&p);
    vdc_defaults(&saved);
    vdc_defaults(&live);
    assert(vdc_set_value(&saved, VDC_PROFILE, VDC_WARM) == 0);
    vdc_suite_record_make(&disk, 8, &saved, &p);
    assert(vdc_user_init() == 0 && vdc_user_restore() == 0);
    assert(!hardware_calls && !saved_count && !cancels && !edit_gate);
    assert(live.values[VDC_PROFILE] == VDC_ORIGINAL);
    assert(vdc_user_get(VDC_PROFILE) == VDC_VALUE_BIAS + VDC_WARM);
    assert(vdc_user_get(VDC_TEMP) == VDC_VALUE_BIAS + 4500);
    assert(vdc_user_set(VDC_AUTO_STATUS, VDC_AUTO_WAIT) == 0 && !cancels);
    auto_state = VDC_AUTO_CHECK;
    assert(vdc_user_set(VDC_TEMP, 4000) == 0 && !hardware_calls && !saved_count && !edit_gate);
    assert(disk.cfg.values[VDC_TEMP] == 4500);
    assert(vdc_auto_request(&disk, &request) == VDC_AUTO_APPLY);
    live = request;
    live.values[VDC_STATUS] = VDC_APPLIED;
    auto_state = VDC_AUTO_DONE;
    assert(vdc_user_get(VDC_ENABLE) == VDC_VALUE_BIAS + 1);
    assert(vdc_user_get(VDC_TEMP) == VDC_VALUE_BIAS + 4500);
    assert(vdc_user_set(VDC_ENABLE, 0) == 0 && !live.values[VDC_ENABLE]);
    assert(vdc_auto_request(&disk, &request) == VDC_AUTO_APPLY && request.values[VDC_ENABLE]);
    /* A Quick Menu selection made while Settings was suspended updates disk
     * and live state. The next edit must advance the new sequence. */
    assert(vdc_quick_request(VDC_COOL, &live, 0, &request) == 0);
    live = request;
    live.values[VDC_STATUS] = VDC_APPLIED;
    vdc_suite_record_make(&disk, 20, &live, &p);
    quick_revision = 1;
    assert(vdc_user_get(VDC_PROFILE) == VDC_VALUE_BIAS + VDC_COOL);
    quick_busy = 1;
    int count = saved_count;
    assert(vdc_user_set(VDC_TEMP, 4000) == 0 && saved_count == count && !edit_gate);
    quick_busy = 0;
    assert(vdc_user_set(VDC_TEMP, 4000) == 0 && !edit_gate);
    assert(disk.sequence == 21 && disk.cfg.values[VDC_TEMP] == 4000 && custom_saves);
    assert(vdc_user_set(VDC_PROFILE, VDC_ORIGINAL) == 0 && !live.values[VDC_ENABLE] && !edit_gate);
    assert(custom.cfg.values[VDC_TEMP] == 4000);
    assert(vdc_auto_request(&disk, &request) == VDC_AUTO_OFF);
    vdc_user_fini();
    /* Opening Settings before any boot work must not cancel startup. */
    vdc_defaults(&live);
    auto_state = VDC_AUTO_WAIT;
    quick_revision = 0;
    assert(vdc_set_value(&saved, VDC_PROFILE, VDC_WARM) == 0);
    vdc_suite_record_make(&disk, 24, &saved, &p);
    assert(vdc_user_init() == 0 && vdc_user_restore() == 0);
    assert(vdc_user_set(VDC_TEMP, 4000) == 0 && auto_state == VDC_AUTO_SKIPPED &&
           live.values[VDC_ENABLE]);
    assert(disk.cfg.values[VDC_TEMP] == 4000 && !edit_gate);
    vdc_user_fini();
    puts(
        "PASS: default profile restore preview, quick/Settings edit exclusion, current sequence, custom backup and original reset");
    return 0;
}
