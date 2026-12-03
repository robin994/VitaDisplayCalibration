#ifndef VDC_BRIGHTNESS_H
#define VDC_BRIGHTNESS_H
#include "suite.h"
#include <stdint.h>

#define VDC_LCD_LEVELS 17
#define VDC_BRIGHTNESS_DEFERRED (-2)
/* Native panel values are not pixel RGB. The LCD curve leaves the upper
 * half and maximum untouched; OLED uses only the native dim command. */
void vdc_lcd_curve(uint8_t out[VDC_LCD_LEVELS]);
int vdc_lcd_stock(const uint8_t in[VDC_LCD_LEVELS]);
int vdc_brightness_apply(int mode);
int vdc_brightness_owned(void);
int vdc_panel_active(void);
#endif
