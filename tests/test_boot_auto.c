#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "boot_auto.h"

static VdcSuiteRecord guard;
static int exists, read_error, create_error, remove_error, corrupt_write, creates, removes;

static int read_guard(const char *path, VdcSuiteRecord *r) {
    assert(!strcmp(path, VDC_AUTO_GUARD));
    if (read_error)
        return read_error;
    if (!exists)
        return VDC_READ_MISSING;
    *r = guard;
    return 0;
}

static int create_guard(const char *path, const VdcSuiteRecord *r) {
    assert(!strcmp(path, VDC_AUTO_GUARD) && !exists);
    creates++;
    guard = *r;
    exists = 1;
    if (corrupt_write)
        guard.checksum ^= 1;
    return create_error;
}

static int remove_guard(const char *path) {
    assert(!strcmp(path, VDC_AUTO_GUARD) && exists);
    removes++;
    if (remove_error)
        return remove_error;
    exists = 0;
    return 0;
}

int main(void) {
    VdcConfig cfg, request;
    VdcSuitePrefs p;
    VdcSuiteRecord r, bad;
    vdc_defaults(&cfg);
    vdc_suite_defaults(&p);
    const VdcAutoIo io = {read_guard, create_guard, remove_guard};
    int detail;
    vdc_suite_record_make(&r, 1, &cfg, &p);
    assert(vdc_auto_request(&r, &request) == VDC_AUTO_OFF);
    assert(vdc_auto_begin(&io, &r, &detail) == VDC_AUTO_OFF && !creates);
    assert(vdc_set_value(&cfg, VDC_PROFILE, VDC_WARM) == 0);
    vdc_suite_record_make(&r, 2, &cfg, &p);
    assert(!r.prefs.auto_boot && !r.cfg.values[VDC_ENABLE]);
    assert(vdc_auto_request(&r, &request) == VDC_AUTO_APPLY);
    assert(request.values[VDC_ENABLE] && request.values[VDC_TEMP] == 4500);
    assert(request.values[VDC_STATUS] == VDC_PENDING);
    assert(vdc_auto_begin(&io, &r, &detail) == VDC_AUTO_APPLY && creates == 1 && exists);
    assert(vdc_auto_begin(&io, &r, &detail) == VDC_AUTO_BLOCKED && creates == 1);
    bad = r;
    bad.sequence++;
    assert(vdc_auto_finish(&io, &bad) < 0 && !removes && exists);
    remove_error = -9;
    assert(vdc_auto_finish(&io, &r) == -9 && exists);
    remove_error = 0;
    assert(vdc_auto_finish(&io, &r) == 0 && !exists);
    assert(vdc_auto_begin(&io, &r, &detail) == VDC_AUTO_APPLY && creates == 2);
    assert(vdc_auto_finish(&io, &r) == 0);
    read_error = -7;
    assert(vdc_auto_begin(&io, &r, &detail) == VDC_AUTO_BLOCKED && detail == -7 && creates == 2);
    read_error = 0;
    create_error = -8;
    assert(vdc_auto_begin(&io, &r, &detail) == VDC_AUTO_ERROR && detail == -8 && exists);
    assert(vdc_auto_begin(&io, &r, &detail) == VDC_AUTO_BLOCKED);
    exists = 0;
    create_error = 0;
    corrupt_write = 1;
    assert(vdc_auto_begin(&io, &r, &detail) == VDC_AUTO_BLOCKED && exists);
    assert(vdc_auto_finish(&io, &r) < 0 && exists);
    bad = r;
    bad.checksum ^= 1;
    assert(vdc_auto_request(&bad, &request) == VDC_AUTO_ERROR);
    assert(vdc_auto_request(0, &request) == VDC_AUTO_ERROR);
    puts(
        "PASS: default restore ignores obsolete opt-in, preserves original colors, verifies durable guard, refuses incomplete/corrupt attempt, rearms only after success");
    return 0;
}
