#include <stddef.h>
#include "diagnostic_record.h"
#define TEST_MAGIC 0x32434456u

static uint32_t digest(const VdcTestRecord *r) {
    const unsigned char *p = (const unsigned char *)r;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < offsetof(VdcTestRecord, checksum); i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

void vdc_test_record_make(VdcTestRecord *r, uint32_t sequence, const VdcConfig *cfg) {
    r->magic = TEST_MAGIC;
    r->sequence = sequence;
    r->cfg = *cfg;
    r->cfg.values[VDC_ENABLE] = 0;
    r->cfg.values[VDC_INVERT] = 0;
    r->cfg.values[VDC_STATUS] = VDC_DISABLED;
    r->checksum = digest(r);
}

int vdc_test_record_valid(const VdcTestRecord *r) {
    return r->magic == TEST_MAGIC && r->checksum == digest(r) && vdc_config_valid(&r->cfg) &&
           !r->cfg.values[VDC_ENABLE] && !r->cfg.values[VDC_INVERT] &&
           r->cfg.values[VDC_STATUS] == VDC_DISABLED;
}

int vdc_test_newer(uint32_t a, uint32_t b) {
    return a != b && (uint32_t)(a - b) < 0x80000000u;
}
