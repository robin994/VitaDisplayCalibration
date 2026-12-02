#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "boot_trial.h"

static VdcSuiteRecord armed, consumed, saved;
static int have_arm, have_pending, fail_consume, fail_verify, calls;

static int read_record(const char *path, VdcSuiteRecord *r) {
    if (!strcmp(path, VDC_TRIAL_ARMED)) {
        if (!have_arm)
            return VDC_READ_MISSING;
        *r = armed;
    } else {
        if (!have_pending)
            return VDC_READ_MISSING;
        *r = consumed;
        if (fail_verify)
            r->checksum ^= 1;
    }
    return 0;
}

static int consume(void) {
    assert(have_arm && !have_pending);
    calls++;
    if (fail_consume == 1)
        return -1;
    consumed = armed;
    have_arm = 0;
    have_pending = 1;
    return fail_consume == 2 ? -1 : 0;
}

static void check(int expected) {
    VdcConfig request, original;
    vdc_defaults(&request);
    original = request;
    const VdcTrialIo io = {read_record, consume};
    int result = vdc_trial_prepare(&io, &saved, &request);
    assert(result == expected);
    if (result == VDC_TRIAL_APPLY)
        assert(have_pending && !have_arm && request.values[VDC_ENABLE] &&
               request.values[VDC_TEMP] == 8500);
    else
        assert(!memcmp(&request, &original, sizeof(request)));
}

int main(void) {
    VdcSuitePrefs p;
    VdcConfig cfg;
    vdc_suite_defaults(&p);
    vdc_defaults(&cfg);
    assert(vdc_set_value(&cfg, VDC_PROFILE, VDC_COOL) == 0);
    cfg.values[VDC_ENABLE] = 1;
    vdc_suite_record_make(&saved, 7, &cfg, &p);
    p.auto_boot = 1;
    vdc_suite_record_make(&armed, 7, &cfg, &p);
    check(VDC_TRIAL_OFF);
    have_arm = 1;
    check(VDC_TRIAL_APPLY);
    assert(calls == 1);
    check(VDC_TRIAL_BLOCKED);
    assert(calls == 1);
    have_pending = 0;
    have_arm = 1;
    fail_consume = 1;
    check(VDC_TRIAL_BLOCKED);
    assert(have_arm && !have_pending);
    fail_consume = 2;
    check(VDC_TRIAL_BLOCKED);
    assert(!have_arm && have_pending);
    check(VDC_TRIAL_BLOCKED);
    have_pending = 0;
    have_arm = 1;
    fail_consume = 0;
    fail_verify = 1;
    check(VDC_TRIAL_BLOCKED);
    assert(!have_arm && have_pending);
    fail_verify = 0;
    have_pending = 0;
    have_arm = 1;
    int prior = calls;
    vdc_suite_record_make(&armed, 6, &cfg, &p);
    check(VDC_TRIAL_ERROR);
    assert(calls == prior);
    vdc_suite_record_make(&armed, 7, &cfg, &p);
    armed.checksum ^= 1;
    check(VDC_TRIAL_ERROR);
    assert(calls == prior);
    p.brightness = 2;
    vdc_suite_record_make(&armed, 7, &cfg, &p);
    check(VDC_TRIAL_ERROR);
    assert(calls == prior);
    puts(
        "PASS: one-shot startup consent, consume before request, no repeat, sync/readback failure, stale and corrupt records, no brightness activation");
    return 0;
}
