#ifndef VDC_IFTU_PROBE_H
#define VDC_IFTU_PROBE_H
#include "vdc.h"
/* Result is immutable after publication. No MMIO writes, including cleanup. */
int vdc_iftu_probe(uint32_t out[VDC_PROBE_WORDS]);
#endif
