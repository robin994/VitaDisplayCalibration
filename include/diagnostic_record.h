#ifndef VDC_DIAGNOSTIC_RECORD_H
#define VDC_DIAGNOSTIC_RECORD_H
#include "vdc.h"

typedef struct {
    uint32_t magic, sequence;
    VdcConfig cfg;
    uint32_t checksum;
} VdcTestRecord;

void vdc_test_record_make(VdcTestRecord *r, uint32_t sequence, const VdcConfig *cfg);
int vdc_test_record_valid(const VdcTestRecord *r);
int vdc_test_newer(uint32_t a, uint32_t b);
#endif
