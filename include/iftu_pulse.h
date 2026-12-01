#ifndef VDC_IFTU_PULSE_H
#define VDC_IFTU_PULSE_H
#include "vdc.h"
/* Pure helpers: accept only the exact identity captured on the test Vita. */
int vdc_pulse_identity(const uint32_t state[VDC_CSC_REGS]);
void vdc_pulse_gray(uint32_t state[VDC_CSC_REGS]);
int vdc_pulse_can_restore(const uint32_t current[VDC_CSC_REGS], const uint32_t target[VDC_CSC_REGS],
                          const uint32_t original[VDC_CSC_REGS]);
#endif
