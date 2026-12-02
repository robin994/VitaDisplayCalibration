#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "suite.h"
#include "brightness.h"

int main(void) {
    VdcSuitePrefs p;
    VdcConfig cfg;
    vdc_suite_defaults(&p);
    vdc_defaults(&cfg);
    assert(vdc_suite_valid(&p));
    assert(vdc_night_temperature(&p, 0, 180, 365, 60) == 0);
    p.night_mode = VDC_NIGHT_MANUAL;
    assert(vdc_night_temperature(&p, 0, 180, 365, 60) == 3500);
    assert(vdc_night_temperature(&p, 12 * 3600, 180, 365, 60) == 6500);
    assert(vdc_night_temperature(&p, 7 * 3600, 180, 365, 60) == 5000);
    assert(vdc_night_temperature(&p, 19 * 3600, 180, 365, 60) == 5000);
    int last = 3500;
    for (int s = 0; s < 86400; s++) {
        int t = vdc_night_temperature(&p, s, 180, 365, 60);
        assert(t >= 3500 && t <= 6500 && t - last <= 10 && last - t <= 10);
        last = t;
    }
    p.sunrise = 23 * 60;
    p.sunset = 6 * 60;
    assert(vdc_night_temperature(&p, 0, 1, 365, 0) == 6500);
    assert(vdc_night_temperature(&p, 12 * 3600, 1, 365, 0) == 3500);
    p.sunrise = p.sunset;
    assert(vdc_night_temperature(&p, 0, 1, 365, 0) == 0);
    int rise, set;
    assert(vdc_solar_times(172, 365, 40, 15, 120, &rise, &set) == 0);
    printf("Summer 40N 15E: %02d:%02d - %02d:%02d\n", rise / 60, rise % 60, set / 60, set % 60);
    assert(rise > 300 && rise < 375 && set > 1200 && set < 1275);
    assert(vdc_solar_times(355, 365, 40, 15, 60, &rise, &set) == 0);
    assert(rise > 420 && rise < 480 && set > 950 && set < 1020);
    assert(vdc_solar_times(172, 365, 80, 0, 0, &rise, &set) == 1);
    assert(vdc_solar_times(355, 365, 80, 0, 0, &rise, &set) == -1);
    assert(vdc_solar_times(172, 365, -80, 0, 0, &rise, &set) == -1);
    vdc_suite_defaults(&p);
    cfg.values[VDC_ENABLE] = 1;
    VdcSuiteRecord r;
    vdc_suite_record_make(&r, 1, &cfg, &p);
    assert(vdc_suite_record_valid(&r) && !r.cfg.values[VDC_ENABLE]);
    p.auto_boot = 1;
    vdc_suite_record_make(&r, 2, &cfg, &p);
    assert(vdc_suite_record_valid(&r) && r.cfg.values[VDC_ENABLE]);
    for (unsigned i = 0; i < sizeof(r); i++) {
        VdcSuiteRecord corrupted = r;
        ((unsigned char *)&corrupted)[i] ^= 1;
        assert(!vdc_suite_record_valid(&corrupted));
    }
    assert(vdc_suite_newer(0, 0xffffffffu));
    assert(vdc_night_slew(6500, 3500, 10) == 6350);
    assert(vdc_night_slew(3500, 6500, 3600) == 3650);
    assert(vdc_night_slew(4500, 4510, 10) == 4510);
    VdcMatrix a, b, c;
    vdc_matrix_temperature(&cfg, &a, 3500);
    vdc_matrix_temperature(&cfg, &b, 3625);
    vdc_matrix_temperature(&cfg, &c, 3750);
    assert(a.v[2][2] < b.v[2][2] && b.v[2][2] < c.v[2][2]);
    uint8_t curve[VDC_LCD_LEVELS];
    vdc_lcd_curve(curve);
    assert(curve[0] == 8 && curve[16] == 255 && curve[8] == 100);
    for (int i = 1; i < VDC_LCD_LEVELS; i++)
        assert(curve[i] > curve[i - 1]);
    assert(!vdc_lcd_stock(curve));
    puts(
        "PASS: smooth 24h transitions, midnight, solar seasons/polar days, boot opt-in and record integrity");
    return 0;
}
