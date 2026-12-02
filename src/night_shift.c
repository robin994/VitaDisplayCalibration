#include "suite.h"

#define Q 1000000
#define DAY_SECONDS 86400
#include "solar_sine.inc"

static int wrap(int value, int mod) {
    int r = value % mod;
    return r < 0 ? r + mod : r;
}

static int32_t sin_deg(int angle) {
    int a = wrap(angle, 360000), sign = 1;
    if (a >= 180000) {
        a -= 180000;
        sign = -1;
    }
    if (a > 90000)
        a = 180000 - a;
    int i = a / 1000, f = a % 1000;
    int32_t v = sin_q[i];
    if (i < 90)
        v += (sin_q[i + 1] - v) * f / 1000;
    return sign * v;
}

static int32_t cos_deg(int angle) {
    return sin_deg(angle + 90000);
}

static int32_t mulq(int32_t a, int32_t b) {
    return (int32_t)((int64_t)a * b / Q);
}

/* NOAA fractional-year approximation. Integer millidegrees and minutes,
 * no FPU required. Civil sunrise/sunset use the standard 90.833 deg zenith. */
int vdc_solar_times(int day, int days, int lat, int lon, int offset, int *rise, int *set) {
    if (!rise || !set || (days != 365 && days != 366) || day < 1 || day > days || lat < -85 ||
        lat > 85 || lon < -180 || lon > 180 || offset < -840 || offset > 840)
        return -2;
    int g = (day - 1) * 360000 / days;
    int32_t c1 = cos_deg(g), s1 = sin_deg(g), c2 = cos_deg(2 * g), s2 = sin_deg(2 * g);
    int32_t c3 = cos_deg(3 * g), s3 = sin_deg(3 * g);
    int32_t eq = 75 + mulq(1868, c1) - mulq(32077, s1) - mulq(14615, c2) - mulq(40849, s2);
    int eq_minutes = (int)((int64_t)eq * 22918 / (100 * Q));
    int32_t dec = 6918 - mulq(399912, c1) + mulq(70257, s1) - mulq(6758, c2) + mulq(907, s2) -
                  mulq(2697, c3) + mulq(1480, s3);
    int decl = (int)((int64_t)dec * 180000 / 3141593);
    int32_t numerator = cos_deg(90833) - mulq(sin_deg(lat * 1000), sin_deg(decl));
    int32_t denominator = mulq(cos_deg(lat * 1000), cos_deg(decl));
    if (denominator <= 0)
        return -2;
    if (numerator >= denominator)
        return -1;
    if (numerator <= -denominator)
        return 1;
    int32_t hcos = (int32_t)((int64_t)numerator * Q / denominator);
    int lo = 0, hi = 180000;
    while (hi - lo > 10) {
        int mid = (lo + hi) / 2;
        if (cos_deg(mid) > hcos)
            lo = mid;
        else
            hi = mid;
    }
    int half = (lo + hi) * 2 / 1000;
    int noon = 720 - 4 * lon - eq_minutes + offset;
    *rise = wrap(noon - half, 1440);
    *set = wrap(noon + half, 1440);
    return 0;
}

/* A smoothstep ramp centered on each boundary, clamped to half the
 * shorter day/night span. This remains continuous across midnight and
 * avoids overlapping ramps in short days/nights at high latitudes. */
int vdc_night_temperature(const VdcSuitePrefs *p, int seconds, int day, int days, int offset) {
    if (!vdc_suite_valid(p) || p->night_mode == VDC_NIGHT_OFF)
        return 0;
    int rise = p->sunrise, set = p->sunset;
    if (p->night_mode == VDC_NIGHT_SOLAR) {
        int rc = vdc_solar_times(day, days, p->latitude, p->longitude, offset, &rise, &set);
        if (rc == 1)
            return p->day_temp;
        if (rc == -1)
            return p->night_temp;
        if (rc != 0)
            return 0;
    }
    int length = wrap((set - rise) * 60, DAY_SECONDS);
    if (!length)
        return 0; /* Ambiguous schedule: leave manual temperature alone. */
    int night = DAY_SECONDS - length;
    int fade = p->transition * 60;
    if (fade > length)
        fade = length;
    if (fade > night)
        fade = night;
    int x = wrap(seconds - rise * 60 + fade / 2, DAY_SECONDS);
    int32_t t;
    if (x < fade) {
        t = (int32_t)((int64_t)x * Q / fade);
    } else if (x < length) {
        t = Q;
    } else if (x < length + fade) {
        t = Q - (int32_t)((int64_t)(x - length) * Q / fade);
    } else {
        t = 0;
    }
    t = mulq(mulq(t, t), 3 * Q - 2 * t);
    int temp = p->night_temp + (int)((int64_t)(p->day_temp - p->night_temp) * t / Q);
    return (temp + 5) / 10 * 10;
}

/* Prevent clock corrections, resume, or editing the schedule from causing
 * a single large CCT jump. Normal smoothstep fades remain unchanged. */
int vdc_night_slew(int previous, int target, int elapsed_seconds) {
    if (previous < 3000 || previous > 10000 || target < 3000 || target > 10000)
        return target;
    if (elapsed_seconds < 1)
        return previous;
    if (elapsed_seconds > 10)
        elapsed_seconds = 10;
    int max_step = 15 * elapsed_seconds;
    if (target > previous + max_step)
        return previous + max_step;
    if (target < previous - max_step)
        return previous - max_step;
    return target;
}
