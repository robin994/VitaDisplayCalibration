#include <assert.h>
#include <stdio.h>
#include "boot_read.h"

static VdcSuiteRecord records[2];
static int rc[2], calls;

static int reader(int slot, VdcSuiteRecord *r) {
    calls++;
    if (!rc[slot])
        *r = records[slot];
    return rc[slot];
}

static void check(int status, int slot, uint32_t sequence) {
    VdcBootReadResult r;
    calls = 0;
    vdc_boot_read(reader, &r);
    assert(calls == 2);
    assert(r.status == status && r.slot == slot && r.sequence == sequence);
    assert(vdc_boot_read_get(&r, VDC_BOOT_READ_STATUS) == status);
    assert(vdc_boot_read_get(&r, VDC_BOOT_READ_SLOT) == slot);
    assert((uint32_t)(vdc_boot_read_get(&r, VDC_BOOT_READ_SEQUENCE_LO) |
                      ((uint32_t)vdc_boot_read_get(&r, VDC_BOOT_READ_SEQUENCE_HI) << 16)) ==
           sequence);
    assert(vdc_boot_read_get(&r, VDC_AUTO_BOOT) == -1);
}

int main(void) {
    VdcConfig cfg;
    VdcSuitePrefs p;
    vdc_defaults(&cfg);
    vdc_suite_defaults(&p);
    p.auto_boot = 1;
    cfg.values[VDC_ENABLE] = 1;
    vdc_suite_record_make(&records[0], 41, &cfg, &p);
    vdc_suite_record_make(&records[1], 42, &cfg, &p);
    check(VDC_READ_OK, 2, 42);
    rc[1] = VDC_READ_MISSING;
    check(VDC_READ_OK, 1, 41);
    rc[0] = VDC_READ_MISSING;
    check(VDC_READ_ERROR, 0, 0);
    rc[0] = 0;
    rc[1] = -3;
    check(VDC_READ_ERROR, 0, 0);
    rc[1] = 0;
    records[1].checksum ^= 1;
    check(VDC_READ_ERROR, 0, 0);
    vdc_suite_record_make(&records[0], 0xffffffffu, &cfg, &p);
    vdc_suite_record_make(&records[1], 0, &cfg, &p);
    check(VDC_READ_OK, 2, 0);
    assert(records[0].cfg.values[VDC_ENABLE] == 1 && records[1].cfg.values[VDC_ENABLE] == 1);
    puts(
        "PASS: read-only startup probe, exact record selection, missing/error distinction, checksum, sequence wrap, no state application");
    return 0;
}
