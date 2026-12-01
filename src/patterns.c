#include <math.h>
#include "patterns.h"

static int clamp8(int x) {
    return x < 0 ? 0 : x > 255 ? 255 : x;
}

void vdc_gamma_lut(int hundredths, uint8_t lut[256]) {
    if (hundredths < 50 || hundredths > 200)
        hundredths = 100;
    double exponent = hundredths / 100.0;
    for (int i = 0; i < 256; i++)
        lut[i] = (uint8_t)clamp8((int)lround(pow(i / 255.0, exponent) * 255.0));
}

int vdc_gamma_match(int target_hundredths) {
    if (target_hundredths < 100 || target_hundredths > 300)
        target_hundredths = 220;
    return clamp8((int)lround(pow(0.5, 100.0 / target_hundredths) * 255.0));
}
