#ifndef VDC_PATTERNS_H
#define VDC_PATTERNS_H
#include <stdint.h>
void vdc_gamma_lut(int hundredths, uint8_t lut[256]);
int vdc_gamma_match(int target_hundredths);
#endif
