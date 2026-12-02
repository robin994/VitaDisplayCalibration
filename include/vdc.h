#ifndef VDC_H
#define VDC_H
#include <stdint.h>

enum VdcKey {
    VDC_ENABLE,
    VDC_TEMP,
    VDC_HUE,
    VDC_SAT,
    VDC_CONTRAST,
    VDC_RED,
    VDC_GREEN,
    VDC_BLUE,
    VDC_TINT,
    VDC_BLUE_FILTER,
    VDC_PROFILE,
    VDC_STATUS,
    VDC_BLACK,
    VDC_WHITE,
    VDC_LIFT,
    VDC_GAMMA_PREVIEW,
    VDC_INVERT,
    VDC_KEY_COUNT
};

enum VdcProfile { VDC_ORIGINAL, VDC_NATURAL, VDC_WARM, VDC_COOL, VDC_VIVID, VDC_NIGHT, VDC_CUSTOM };

enum VdcStatus {
    VDC_DISABLED,
    VDC_PENDING,
    VDC_APPLIED,
    VDC_UNSUPPORTED,
    VDC_HW_ERROR,
    VDC_CONFIG_ERROR
};

#define VDC_VALUE_BIAS 10000
#define VDC_DIAG_SAVE_KEY 100
#define VDC_DIAG_PROBE_KEY 101
#define VDC_LIVE_REASON_KEY 102
#define VDC_PROBE_WORD_BASE 200
#define VDC_PROBE_WORDS 37
#define VDC_Q 10000
#define VDC_CSC_ONE 512
#define VDC_CSC_MASK 0xFFFu

typedef struct {
    int32_t values[VDC_KEY_COUNT];
} VdcConfig;

typedef struct {
    int32_t v[3][3];
    int32_t black, white, lift;
} VdcMatrix;

void vdc_defaults(VdcConfig *cfg);
int vdc_validate_value(int key, int value);
int vdc_set_value(VdcConfig *cfg, int key, int value);
int vdc_config_valid(const VdcConfig *cfg);
void vdc_matrix(const VdcConfig *cfg, VdcMatrix *out);
/* A scheduled temperature may use finer steps than the native menu. */
void vdc_matrix_temperature(const VdcConfig *cfg, VdcMatrix *out, int temperature);
uint32_t vdc_csc_encode(int32_t value);
int32_t vdc_csc_decode(uint32_t value);
int vdc_csc_baseline(const uint32_t matrix[9]);
void vdc_compose_csc(const VdcMatrix *matrix, const uint32_t baseline[9], uint32_t out[9]);
/* CSC1 layout: two offsets, nine coefficients, four clamp registers. */
#define VDC_CSC_REGS 15
int vdc_csc_state_valid(const uint32_t base[VDC_CSC_REGS]);
void vdc_compose_state(const VdcMatrix *matrix, const uint32_t base[VDC_CSC_REGS],
                       uint32_t out[VDC_CSC_REGS]);
int vdc_key_range(int key, int *lo, int *hi, int *step);
/* Scalar-only kernel syscalls. Get returns VDC_VALUE_BIAS + value, or a negative error. */
int vdcGet(int key);
int vdcSet(int key, int value);
#endif
