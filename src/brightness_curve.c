#include "brightness.h"

/* Stock LCD PWM lookup signature, as documented by VitaBright research.
 * Do not substitute any bytes unless the complete native table matches. */
static const uint8_t stock[VDC_LCD_LEVELS] = {31,  37,  43,  50,  58,  67,  77,  88, 100,
                                              114, 129, 147, 166, 182, 203, 227, 255};

int vdc_lcd_stock(const uint8_t in[VDC_LCD_LEVELS]) {
    for (unsigned i = 0; i < VDC_LCD_LEVELS; i++)
        if (in[i] != stock[i])
            return 0;
    return 1;
}

void vdc_lcd_curve(uint8_t out[VDC_LCD_LEVELS]) {
    /* Conservative monotonic extension; retain every level from index 8. */
    for (unsigned i = 0; i < VDC_LCD_LEVELS; i++) {
        unsigned scale = i < 8 ? 25 + 75 * i / 8 : 100;
        out[i] = (uint8_t)((stock[i] * scale + 50) / 100);
    }
}
