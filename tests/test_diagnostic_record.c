#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "diagnostic_record.h"

int main(void) {
    VdcConfig cfg;
    VdcTestRecord r, bad;
    vdc_defaults(&cfg);
    assert(vdc_set_value(&cfg, VDC_TEMP, 4500) == 0);
    assert(vdc_set_value(&cfg, VDC_SAT, 125) == 0);
    cfg.values[VDC_ENABLE] = 1;
    cfg.values[VDC_INVERT] = 1;
    cfg.values[VDC_STATUS] = VDC_APPLIED;
    vdc_test_record_make(&r, 7, &cfg);
    assert(vdc_test_record_valid(&r));
    assert(r.cfg.values[VDC_TEMP] == 4500 && r.cfg.values[VDC_SAT] == 125);
    assert(!r.cfg.values[VDC_ENABLE] && !r.cfg.values[VDC_INVERT] && !r.cfg.values[VDC_STATUS]);
    for (size_t i = 0; i < sizeof(r); i++) {
        bad = r;
        ((unsigned char *)&bad)[i] ^= 1;
        assert(!vdc_test_record_valid(&bad));
    }
    cfg.values[VDC_TEMP] = 99999;
    vdc_test_record_make(&bad, 8, &cfg);
    assert(!vdc_test_record_valid(&bad));
    assert(vdc_test_newer(8, 7));
    assert(!vdc_test_newer(7, 8));
    assert(!vdc_test_newer(7, 7));
    assert(vdc_test_newer(0, 0xffffffffu));
    assert(!vdc_test_newer(0xffffffffu, 0));
    puts(
        "PASS: diagnostic persistence, corruption rejection, sequence wrap, hardware flags stripped");
    return 0;
}
