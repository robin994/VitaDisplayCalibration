#include "vdc.h"

static int32_t mul(int32_t a, int32_t b) {
    int64_t p = (int64_t)a * b;
    return (int32_t)((p + (p >= 0 ? VDC_Q / 2 : -VDC_Q / 2)) / VDC_Q);
}

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static const int ranges[VDC_KEY_COUNT][3] = {
    {0, 1, 1},    {3000, 10000, 250}, {-180, 180, 5}, {0, 150, 5},  {70, 130, 5}, {80, 120, 5},
    {80, 120, 5}, {80, 120, 5},       {-20, 20, 5},   {0, 50, 5},   {0, 6, 1},    {0, 5, 1},
    {0, 20, 1},   {80, 100, 1},       {0, 15, 1},     {50, 200, 5}, {0, 1, 1}};

int vdc_key_range(int key, int *lo, int *hi, int *step) {
    if (key < 0 || key >= VDC_KEY_COUNT || !lo || !hi || !step)
        return -1;
    *lo = ranges[key][0];
    *hi = ranges[key][1];
    *step = ranges[key][2];
    return 0;
}

void vdc_defaults(VdcConfig *cfg) {
    const int d[VDC_KEY_COUNT] = {
        0, 6500, 0, 100, 100, 100, 100, 100, 0, 0, VDC_ORIGINAL, VDC_DISABLED, 0, 100, 0, 100, 0};
    for (int i = 0; i < VDC_KEY_COUNT; i++)
        cfg->values[i] = d[i];
}

int vdc_validate_value(int key, int value) {
    if (key < 0 || key >= VDC_KEY_COUNT)
        return 0;
    return value >= ranges[key][0] && value <= ranges[key][1] &&
           (value - ranges[key][0]) % ranges[key][2] == 0;
}

int vdc_config_valid(const VdcConfig *cfg) {
    for (int k = 0; k < VDC_KEY_COUNT; k++)
        if (!vdc_validate_value(k, cfg->values[k]))
            return 0;
    return 1;
}

int vdc_set_value(VdcConfig *cfg, int key, int value) {
    if (!vdc_validate_value(key, value) || key == VDC_STATUS)
        return -1;
    if (key == VDC_PROFILE && value != VDC_CUSTOM) {
        int enabled = cfg->values[VDC_ENABLE];
        vdc_defaults(cfg);
        cfg->values[VDC_ENABLE] = enabled;
        cfg->values[VDC_PROFILE] = value;
        switch (value) {
        case VDC_NATURAL:
            cfg->values[VDC_SAT] = 95;
            break;
        case VDC_WARM:
            cfg->values[VDC_TEMP] = 4500;
            break;
        case VDC_COOL:
            cfg->values[VDC_TEMP] = 8500;
            break;
        case VDC_VIVID:
            cfg->values[VDC_SAT] = 130;
            cfg->values[VDC_CONTRAST] = 110;
            break;
        case VDC_NIGHT:
            cfg->values[VDC_TEMP] = 3500;
            cfg->values[VDC_BLUE_FILTER] = 25;
            break;
        default:
            cfg->values[VDC_ENABLE] = 0;
            break;
        }
    } else {
        cfg->values[key] = value;
        if ((key >= VDC_TEMP && key <= VDC_BLUE_FILTER) || (key >= VDC_BLACK && key <= VDC_LIFT) ||
            key == VDC_INVERT)
            cfg->values[VDC_PROFILE] = VDC_CUSTOM;
    }
    return 0;
}

/* Approximate white point multipliers in encoded RGB; 6500 K is exact identity.
 * Values are normalized relative to the neutral estimate, not colorimeter data. */
static const int32_t whitepoint[][3] = {
    {10000, 6973, 4396},   /* 3000 K */
    {10000, 7287, 5048},   /* 3250 K */
    {10000, 7577, 5632},   /* 3500 K */
    {10000, 7847, 6160},   /* 3750 K */
    {10000, 8099, 6642},   /* 4000 K */
    {10000, 8337, 7086},   /* 4250 K */
    {10000, 8561, 7496},   /* 4500 K */
    {10000, 8772, 7878},   /* 4750 K */
    {10000, 8973, 8236},   /* 5000 K */
    {10000, 9164, 8572},   /* 5250 K */
    {10000, 9346, 8888},   /* 5500 K */
    {10000, 9520, 9188},   /* 5750 K */
    {10000, 9687, 9472},   /* 6000 K */
    {10000, 9846, 9742},   /* 6250 K */
    {10000, 10000, 10000}, /* 6500 K */
    {9694, 9549, 10000},   /* 6750 K */
    {9329, 9344, 10000},   /* 7000 K */
    {9056, 9187, 10000},   /* 7250 K */
    {8839, 9062, 10000},   /* 7500 K */
    {8659, 8957, 10000},   /* 7750 K */
    {8506, 8867, 10000},   /* 8000 K */
    {8374, 8789, 10000},   /* 8250 K */
    {8257, 8719, 10000},   /* 8500 K */
    {8153, 8656, 10000},   /* 8750 K */
    {8059, 8600, 10000},   /* 9000 K */
    {7974, 8548, 10000},   /* 9250 K */
    {7895, 8500, 10000},   /* 9500 K */
    {7823, 8456, 10000},   /* 9750 K */
    {7756, 8415, 10000},   /* 10000 K */
};
static const int16_t sine[73] = {
    0,     -872,  -1736, -2588, -3420, -4226,  -5000, -5736, -6428, -7071, -7660, -8192, -8660,
    -9063, -9397, -9659, -9848, -9962, -10000, -9962, -9848, -9659, -9397, -9063, -8660, -8192,
    -7660, -7071, -6428, -5736, -5000, -4226,  -3420, -2588, -1736, -872,  0,     872,   1736,
    2588,  3420,  4226,  5000,  5736,  6428,   7071,  7660,  8192,  8660,  9063,  9397,  9659,
    9848,  9962,  10000, 9962,  9848,  9659,   9397,  9063,  8660,  8192,  7660,  7071,  6428,
    5736,  5000,  4226,  3420,  2588,  1736,   872,   0};
static const int16_t cosine[73] = {
    -10000, -9962, -9848, -9659, -9397, -9063, -8660, -8192, -7660, -7071, -6428, -5736, -5000,
    -4226,  -3420, -2588, -1736, -872,  0,     872,   1736,  2588,  3420,  4226,  5000,  5736,
    6428,   7071,  7660,  8192,  8660,  9063,  9397,  9659,  9848,  9962,  10000, 9962,  9848,
    9659,   9397,  9063,  8660,  8192,  7660,  7071,  6428,  5736,  5000,  4226,  3420,  2588,
    1736,   872,   0,     -872,  -1736, -2588, -3420, -4226, -5000, -5736, -6428, -7071, -7660,
    -8192,  -8660, -9063, -9397, -9659, -9848, -9962, -10000};

void vdc_matrix_temperature(const VdcConfig *cfg, VdcMatrix *out, int temperature) {
    const int32_t luma[3] = {2126, 7152, 722};
    VdcConfig fallback;
    if (!vdc_config_valid(cfg)) {
        vdc_defaults(&fallback);
        cfg = &fallback;
    }
    const int32_t *p = cfg->values;
    out->black = p[VDC_BLACK];
    out->white = p[VDC_WHITE];
    out->lift = p[VDC_LIFT];
    int32_t sat = p[VDC_SAT] * 100;
    int i = (p[VDC_HUE] + 180) / 5;
    int32_t s = sine[i], c = cosine[i];
    int32_t gain[3];
    int temp = temperature >= 3000 && temperature <= 10000 ? temperature : p[VDC_TEMP];
    int index = (temp - 3000) / 250, fraction = (temp - 3000) % 250;
    for (int row = 0; row < 3; row++) {
        int32_t white = whitepoint[index][row];
        if (fraction)
            white += (whitepoint[index + 1][row] - white) * fraction / 250;
        gain[row] = mul(white, p[VDC_RED + row] * 100);
        gain[row] = mul(gain[row], p[VDC_CONTRAST] * 100);
    }
    gain[0] = mul(gain[0], VDC_Q - p[VDC_TINT] * 25);
    gain[1] = mul(gain[1], VDC_Q + p[VDC_TINT] * 50);
    gain[2] = mul(gain[2], VDC_Q - p[VDC_TINT] * 25);
    gain[2] = mul(gain[2], VDC_Q - p[VDC_BLUE_FILTER] * 100);
    for (int col = 0; col < 3; col++) {
        int32_t y = luma[col];
        if (p[VDC_HUE] == 0) {
            for (int row = 0; row < 3; row++)
                out->v[row][col] = mul(gain[row], y + mul(sat, (row == col ? VDC_Q : 0) - y));
        } else {
            /* Rotate BT.709 chroma while keeping the luma axis fixed. */
            int32_t cb = (int32_t)(((int64_t)((col == 2 ? VDC_Q : 0) - y) * VDC_Q) / 18556);
            int32_t cr = (int32_t)(((int64_t)((col == 0 ? VDC_Q : 0) - y) * VDC_Q) / 15748);
            int32_t u = mul(sat, mul(c, cb) - mul(s, cr));
            int32_t v = mul(sat, mul(s, cb) + mul(c, cr));
            out->v[0][col] = mul(gain[0], y + mul(15748, v));
            out->v[1][col] = mul(gain[1], y - mul(1873, u) - mul(4681, v));
            out->v[2][col] = mul(gain[2], y + mul(18556, u));
        }
    }
    /* Exact row sum for neutral gray, despite fixed-point roundoff. */
    for (int row = 0; row < 3; row++)
        out->v[row][row] += gain[row] - out->v[row][0] - out->v[row][1] - out->v[row][2];
}

void vdc_matrix(const VdcConfig *cfg, VdcMatrix *out) {
    vdc_matrix_temperature(cfg, out, 0);
}

uint32_t vdc_csc_encode(int32_t value) {
    return (uint32_t)clamp(value, -2048, 2047) & VDC_CSC_MASK;
}

int32_t vdc_csc_decode(uint32_t value) {
    int32_t v = (int32_t)(value & VDC_CSC_MASK);
    return v & 0x800 ? v - 4096 : v;
}

int vdc_csc_baseline(const uint32_t matrix[9]) {
    /* Only take ownership of plausible native RGB diagonal matrices. */
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) {
            uint32_t raw = matrix[r * 3 + c];
            if (raw & ~VDC_CSC_MASK)
                return 0;
            int32_t v = vdc_csc_decode(raw);
            if (r == c ? (v < 256 || v > 768) : v != 0)
                return 0;
        }
    return 1;
}

void vdc_compose_csc(const VdcMatrix *matrix, const uint32_t baseline[9], uint32_t out[9]) {
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) {
            /* Native baseline is diagonal; preserve its RGB range scaling. */
            out[r * 3 + c] =
                vdc_csc_encode(mul(matrix->v[r][c], vdc_csc_decode(baseline[r * 3 + r])));
        }
}

int vdc_csc_state_valid(const uint32_t base[VDC_CSC_REGS]) {
    if (!vdc_csc_baseline(base + 2))
        return 0;
    /* Accept only nonnegative baseline offsets and sane native RGB ranges. */
    if (base[0] > 511 || base[1] > 511)
        return 0;
    for (int i = 11; i < 15; i++)
        if (base[i] > 1023)
            return 0;
    if (base[11] <= base[12] || base[13] <= base[14])
        return 0;
    return base[11] - base[12] >= 512 && base[13] - base[14] >= 512;
}

void vdc_compose_state(const VdcMatrix *matrix, const uint32_t base[VDC_CSC_REGS],
                       uint32_t out[VDC_CSC_REGS]) {
    for (int i = 0; i < VDC_CSC_REGS; i++)
        out[i] = base[i];
    if (!vdc_csc_state_valid(base))
        return;
    VdcMatrix m = *matrix;
    /* A positive shadow lift uses the documented post-add fields. Reduce
     * the gain to keep the white endpoint roughly constant. Never write a
     * negative or out-of-range offset; its signedness is not established. */
    int lift = clamp(m.lift, 0, 15);
    int lift0 = (int)(base[11] - base[12]) * lift / 100;
    int lift12 = (int)(base[13] - base[14]) * lift / 100;
    if (lift0 > 511 - (int)base[0])
        lift0 = 511 - (int)base[0];
    if (lift12 > 511 - (int)base[1])
        lift12 = 511 - (int)base[1];
    int scale = 10000;
    if (lift > 0) {
        int s0 = lift0 * 10000 / (int)(base[11] - base[12]);
        int s12 = lift12 * 10000 / (int)(base[13] - base[14]);
        scale -= s0 < s12 ? s0 : s12;
    }
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            m.v[r][c] = mul(m.v[r][c], scale);
    vdc_compose_csc(&m, base + 2, out + 2);
    out[0] += lift0;
    out[1] += lift12;
    int black = clamp(m.black, 0, 20), white = clamp(m.white, 80, 100);
    for (int i = 11; i <= 13; i += 2) {
        uint32_t span = base[i] - base[i + 1];
        out[i] = base[i + 1] + span * (unsigned)white / 100;
        out[i + 1] = base[i + 1] + span * (unsigned)black / 100;
    }
}
