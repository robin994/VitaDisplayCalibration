#include <stddef.h>
#include "suite.h"

#define SUITE_MAGIC 0x33534456u

void vdc_suite_defaults(VdcSuitePrefs *p) {
    *p = (VdcSuitePrefs){0, 0, 0, 6500, 3500, 7 * 60, 19 * 60, 60, 0, 0};
}

int vdc_suite_set(VdcSuitePrefs *p, int key, int v) {
    switch (key) {
    case VDC_AUTO_BOOT:
        if (v < 0 || v > 1)
            return -1;
        p->auto_boot = v;
        break;
    case VDC_BRIGHTNESS_MODE:
        if (v < 0 || v > VDC_BRIGHTNESS_LCD_CURVE)
            return -1;
        p->brightness = v;
        break;
    case VDC_NIGHT_MODE:
        if (v < 0 || v > VDC_NIGHT_SOLAR)
            return -1;
        p->night_mode = v;
        break;
    case VDC_DAY_TEMP:
    case VDC_NIGHT_TEMP:
        if (!vdc_validate_value(VDC_TEMP, v))
            return -1;
        if (key == VDC_DAY_TEMP)
            p->day_temp = v;
        else
            p->night_temp = v;
        break;
    case VDC_SUNRISE_MIN:
    case VDC_SUNSET_MIN:
        if (v < 0 || v >= 1440 || v % 15)
            return -1;
        if (key == VDC_SUNRISE_MIN)
            p->sunrise = v;
        else
            p->sunset = v;
        break;
    case VDC_TRANSITION_MIN:
        if (v < 15 || v > 120 || v % 15)
            return -1;
        p->transition = v;
        break;
    case VDC_LATITUDE:
        if (v < -85 || v > 85 || v % 5)
            return -1;
        p->latitude = v;
        break;
    case VDC_LONGITUDE:
        if (v < -180 || v > 180 || v % 5)
            return -1;
        p->longitude = v;
        break;
    default:
        return -1;
    }
    return 0;
}

int vdc_suite_get(const VdcSuitePrefs *p, int key) {
    switch (key) {
    case VDC_AUTO_BOOT:
        return p->auto_boot;
    case VDC_BRIGHTNESS_MODE:
        return p->brightness;
    case VDC_NIGHT_MODE:
        return p->night_mode;
    case VDC_DAY_TEMP:
        return p->day_temp;
    case VDC_NIGHT_TEMP:
        return p->night_temp;
    case VDC_SUNRISE_MIN:
        return p->sunrise;
    case VDC_SUNSET_MIN:
        return p->sunset;
    case VDC_TRANSITION_MIN:
        return p->transition;
    case VDC_LATITUDE:
        return p->latitude;
    case VDC_LONGITUDE:
        return p->longitude;
    default:
        return -1;
    }
}

int vdc_suite_valid(const VdcSuitePrefs *p) {
    VdcSuitePrefs test;
    vdc_suite_defaults(&test);
    const int keys[] = {VDC_AUTO_BOOT,  VDC_BRIGHTNESS_MODE, VDC_NIGHT_MODE, VDC_DAY_TEMP,
                        VDC_NIGHT_TEMP, VDC_SUNRISE_MIN,     VDC_SUNSET_MIN, VDC_TRANSITION_MIN,
                        VDC_LATITUDE,   VDC_LONGITUDE};
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        if (vdc_suite_set(&test, keys[i], vdc_suite_get(p, keys[i])) < 0)
            return 0;
    return 1;
}

static uint32_t checksum(const VdcSuiteRecord *r) {
    const unsigned char *p = (const unsigned char *)r;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < offsetof(VdcSuiteRecord, checksum); i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

void vdc_suite_record_make(VdcSuiteRecord *r, uint32_t seq, const VdcConfig *cfg,
                           const VdcSuitePrefs *prefs) {
    r->magic = SUITE_MAGIC;
    r->sequence = seq;
    r->cfg = *cfg;
    r->prefs = *prefs;
    if (!prefs->auto_boot)
        r->cfg.values[VDC_ENABLE] = 0;
    r->cfg.values[VDC_STATUS] = VDC_DISABLED;
    r->cfg.values[VDC_INVERT] = 0;
    r->checksum = checksum(r);
}

int vdc_suite_record_valid(const VdcSuiteRecord *r) {
    return r->magic == SUITE_MAGIC && r->checksum == checksum(r) && vdc_config_valid(&r->cfg) &&
           vdc_suite_valid(&r->prefs) && r->cfg.values[VDC_STATUS] == VDC_DISABLED &&
           !r->cfg.values[VDC_INVERT] && (r->prefs.auto_boot || !r->cfg.values[VDC_ENABLE]);
}

int vdc_suite_newer(uint32_t a, uint32_t b) {
    return a != b && (uint32_t)(a - b) < 0x80000000u;
}
