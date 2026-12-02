#ifndef VDC_SUITE_H
#define VDC_SUITE_H
#include "vdc.h"

/* Separate from the v0.1 color record, whose on-disk ABI remains intact. */
enum VdcSuiteKey {
    VDC_AUTO_BOOT = 110,
    VDC_BOOT_STATUS,
    VDC_BRIGHTNESS_MODE,
    VDC_BRIGHTNESS_STATUS,
    VDC_NIGHT_MODE,
    VDC_DAY_TEMP,
    VDC_NIGHT_TEMP,
    VDC_SUNRISE_MIN,
    VDC_SUNSET_MIN,
    VDC_TRANSITION_MIN,
    VDC_LATITUDE,
    VDC_LONGITUDE,
    VDC_EFFECTIVE_TEMP,
    VDC_BOOT_CONSENT,
    VDC_SAVED_BRIGHTNESS,
    VDC_BOOT_CLAIM = 130,
    VDC_BOOT_COMMIT,
    VDC_BOOT_ABORT,
    VDC_SERVICE_STATUS,
    VDC_SERVICE_TEMP,
    VDC_BOOT_USER_TOUCH,
    VDC_BOOT_COMMITTED,
    VDC_BOOT_STAGE_BASE = 400
};

enum VdcBrightnessMode { VDC_BRIGHTNESS_STOCK, VDC_BRIGHTNESS_DIM, VDC_BRIGHTNESS_LCD_CURVE };

enum VdcBootStatus {
    VDC_BOOT_IDLE,
    VDC_BOOT_WAITING,
    VDC_BOOT_APPLIED,
    VDC_BOOT_BLOCKED,
    VDC_BOOT_FAILED,
    VDC_BOOT_SKIPPED,
    VDC_BOOT_NEEDS_CONSENT
};

enum VdcNightMode { VDC_NIGHT_OFF, VDC_NIGHT_MANUAL, VDC_NIGHT_SOLAR };

/* Native list actions: ordinary Enable (1) is not sufficient consent. */
#define VDC_BOOT_ACCEPT_AND_ENABLE 2

typedef struct {
    int32_t auto_boot, brightness, night_mode, day_temp, night_temp;
    int32_t sunrise, sunset, transition, latitude, longitude;
} VdcSuitePrefs;

typedef struct {
    uint32_t magic, sequence;
    VdcConfig cfg;
    VdcSuitePrefs prefs;
    uint32_t checksum;
} VdcSuiteRecord;

void vdc_suite_defaults(VdcSuitePrefs *prefs);
int vdc_suite_set(VdcSuitePrefs *prefs, int key, int value);
int vdc_suite_get(const VdcSuitePrefs *prefs, int key);
int vdc_suite_valid(const VdcSuitePrefs *prefs);
void vdc_suite_record_make(VdcSuiteRecord *r, uint32_t sequence, const VdcConfig *cfg,
                           const VdcSuitePrefs *prefs);
int vdc_suite_record_valid(const VdcSuiteRecord *r);
int vdc_suite_newer(uint32_t a, uint32_t b);
/* Day of year (1-based), year length, local UTC offset in minutes. The solar
 * result is -1 for polar night, +1 for polar day, zero for normal rise/set. */
int vdc_solar_times(int day, int year_days, int latitude, int longitude, int utc_offset, int *rise,
                    int *set);
int vdc_night_temperature(const VdcSuitePrefs *prefs, int seconds, int day, int year_days,
                          int utc_offset);
int vdc_night_slew(int previous, int target, int elapsed_seconds);

#endif
