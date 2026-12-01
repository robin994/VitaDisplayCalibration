#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vdc.h"
#include "layout.h"
#include "iftu_backend.h"
#include "patterns.h"
void vdc_test_bind_regs(volatile uint32_t *base, int head);
static int checks;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        checks++;                                                                                  \
        if (!(x)) {                                                                                \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x);                                   \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static void identity(VdcMatrix *m) {
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            CHECK(m->v[r][c] == (r == c ? VDC_Q : 0));
}

static int sum(VdcMatrix *m, int r) {
    return m->v[r][0] + m->v[r][1] + m->v[r][2];
}

static void math_tests(void) {
    VdcConfig cfg;
    VdcMatrix m;
    vdc_defaults(&cfg);
    CHECK(vdc_config_valid(&cfg));
    vdc_matrix(&cfg, &m);
    identity(&m);
    CHECK(vdc_set_value(&cfg, VDC_TEMP, 6501) < 0);
    CHECK(vdc_set_value(&cfg, VDC_HUE, -185) < 0);
    CHECK(vdc_set_value(&cfg, VDC_STATUS, 1) < 0);
    CHECK(vdc_set_value(&cfg, -1, 1) < 0);
    CHECK(vdc_set_value(&cfg, VDC_SAT, 0) == 0);
    vdc_matrix(&cfg, &m);
    for (int r = 0; r < 3; r++) {
        CHECK(m.v[r][0] == 2126 && m.v[r][1] == 7152 && m.v[r][2] == 722);
        CHECK(sum(&m, r) == 10000);
    }
    vdc_defaults(&cfg);
    for (int h = -180; h <= 180; h += 5)
        for (int s = 0; s <= 150; s += 5) {
            vdc_set_value(&cfg, VDC_HUE, h);
            vdc_set_value(&cfg, VDC_SAT, s);
            vdc_matrix(&cfg, &m);
            for (int r = 0; r < 3; r++)
                CHECK(sum(&m, r) == 10000);
        }
    vdc_defaults(&cfg);
    vdc_set_value(&cfg, VDC_TEMP, 3500);
    vdc_matrix(&cfg, &m);
    CHECK(m.v[0][0] > m.v[2][2]);
    vdc_set_value(&cfg, VDC_TEMP, 10000);
    vdc_matrix(&cfg, &m);
    CHECK(m.v[2][2] > m.v[0][0]);
    vdc_defaults(&cfg);
    vdc_set_value(&cfg, VDC_BLUE_FILTER, 50);
    vdc_matrix(&cfg, &m);
    CHECK(m.v[2][2] == 5000 && m.v[0][0] == 10000 && m.v[1][1] == 10000);
    vdc_set_value(&cfg, VDC_PROFILE, VDC_VIVID);
    CHECK(cfg.values[VDC_SAT] == 130 && cfg.values[VDC_CONTRAST] == 110);
    vdc_set_value(&cfg, VDC_ENABLE, 1);
    vdc_set_value(&cfg, VDC_PROFILE, VDC_ORIGINAL);
    CHECK(!cfg.values[VDC_ENABLE]);
    vdc_matrix(&cfg, &m);
    identity(&m);
    for (int k = -2048; k <= 2047; k++)
        CHECK(vdc_csc_decode(vdc_csc_encode(k)) == k);
    CHECK(vdc_csc_decode(vdc_csc_encode(8000)) == 2047);
    CHECK(vdc_csc_decode(vdc_csc_encode(-8000)) == -2048);
    uint32_t base[9] = {512, 0, 0, 0, 439, 0, 0, 0, 512}, out[9];
    CHECK(vdc_csc_baseline(base));
    vdc_compose_csc(&m, base, out);
    CHECK(!memcmp(base, out, sizeof(out)));
    base[1] = 0x100;
    CHECK(!vdc_csc_baseline(base));
    uint32_t state[VDC_CSC_REGS] = {64, 64, 439, 0, 0, 0, 439, 0, 0, 0, 439, 940, 64, 940, 64};
    uint32_t adjusted[VDC_CSC_REGS];
    CHECK(vdc_csc_state_valid(state));
    vdc_compose_state(&m, state, adjusted);
    CHECK(!memcmp(state, adjusted, sizeof(state)));
    vdc_set_value(&cfg, VDC_BLACK, 10);
    vdc_set_value(&cfg, VDC_WHITE, 90);
    vdc_set_value(&cfg, VDC_LIFT, 5);
    vdc_matrix(&cfg, &m);
    vdc_compose_state(&m, state, adjusted);
    CHECK(adjusted[0] == 107 && adjusted[1] == 107);
    CHECK(adjusted[11] == 852 && adjusted[12] == 151 && adjusted[13] == 852 && adjusted[14] == 151);
    CHECK(adjusted[2] < 439 && adjusted[6] < 439 && adjusted[10] < 439);
    CHECK(cfg.values[VDC_PROFILE] == VDC_CUSTOM);
    CHECK(vdc_set_value(&cfg, VDC_BLACK, -1) < 0 && vdc_set_value(&cfg, VDC_WHITE, 79) < 0 &&
          vdc_set_value(&cfg, VDC_LIFT, 16) < 0);
    state[11] = 0;
    CHECK(!vdc_csc_state_valid(state));
    vdc_compose_state(&m, state, adjusted);
    CHECK(!memcmp(state, adjusted, sizeof(state)));
    vdc_defaults(&cfg);
    vdc_set_value(&cfg, VDC_GAMMA_PREVIEW, 150);
    vdc_matrix(&cfg, &m);
    identity(&m);
    cfg.values[VDC_TEMP] = 999999;
    vdc_matrix(&cfg, &m);
    identity(&m);
    /* Broad combinations across all supported temperature and color ranges. */
    vdc_defaults(&cfg);
    for (int t = 3000; t <= 10000; t += 250)
        for (int h = -180; h <= 180; h += 15)
            for (int sat = 0; sat <= 150; sat += 25)
                for (int ct = 70; ct <= 130; ct += 15) {
                    vdc_set_value(&cfg, VDC_TEMP, t);
                    vdc_set_value(&cfg, VDC_HUE, h);
                    vdc_set_value(&cfg, VDC_SAT, sat);
                    vdc_set_value(&cfg, VDC_CONTRAST, ct);
                    vdc_set_value(&cfg, VDC_BLUE, 80);
                    vdc_set_value(&cfg, VDC_BLUE_FILTER, 50);
                    vdc_matrix(&cfg, &m);
                    for (int r = 0; r < 3; r++)
                        CHECK(sum(&m, r) > 0);
                }
}

#define REG(o) mmio[(o) / 4]
static uint32_t mmio[0x3000 / 4];

static void init_plane(int p, uint32_t d) {
    REG(p * 0x1000 + 0x100) = 1;
    for (int i = 0; i < 9; i++)
        REG(p * 0x1000 + 0x138 + 4 * i) = (i % 4 == 0) ? d : 0;
    REG(p * 0x1000 + 0x130) = 64;
    REG(p * 0x1000 + 0x134) = 64;
    REG(p * 0x1000 + 0x15c) = 940;
    REG(p * 0x1000 + 0x160) = 64;
    REG(p * 0x1000 + 0x164) = 940;
    REG(p * 0x1000 + 0x168) = 64;
}

static void hw_tests(void) {
    VdcConfig cfg;
    VdcMatrix m;
    vdc_defaults(&cfg);
    vdc_set_value(&cfg, VDC_SAT, 0);
    vdc_matrix(&cfg, &m);
    vdc_test_bind_regs(mmio, 0);
    REG(0x2000) = 1;
    init_plane(0, 512);
    init_plane(1, 439);
    REG(0x10c) = 0x395;
    uint32_t original[sizeof(mmio) / sizeof(mmio[0])];
    memcpy(original, mmio, sizeof(mmio));
    CHECK(vdc_hw_apply(&m) == VDC_APPLIED);
    CHECK(vdc_hw_owned());
    CHECK(REG(0x130) == 64 && REG(0x134) == 64 && REG(0x15c) == 940 && REG(0x10c) == 0x395);
    CHECK(REG(0x138) != 512 && REG(0x13c) != 0);
    uint32_t applied[sizeof(mmio) / sizeof(mmio[0])];
    memcpy(applied, mmio, sizeof(mmio));
    CHECK(vdc_hw_apply(&m) == VDC_APPLIED);
    CHECK(!memcmp(applied, mmio, sizeof(mmio)));
    vdc_set_value(&cfg, VDC_BLACK, 10);
    vdc_set_value(&cfg, VDC_WHITE, 90);
    vdc_set_value(&cfg, VDC_LIFT, 5);
    vdc_matrix(&cfg, &m);
    CHECK(vdc_hw_apply(&m) == VDC_APPLIED);
    CHECK(REG(0x130) == 107 && REG(0x134) == 107 && REG(0x15c) == 852 && REG(0x160) == 151 &&
          REG(0x10c) == 0x395);
    REG(0x2000) = 0;
    CHECK(vdc_hw_restore() == VDC_PENDING);
    REG(0x2000) = 1;
    CHECK(vdc_hw_restore() == VDC_DISABLED && !vdc_hw_owned());
    CHECK(!memcmp(original, mmio, sizeof(mmio)));
    vdc_hw_close();
    /* Never alter an unknown CSC or enable one that the OS disabled. */
    vdc_test_bind_regs(mmio, 0);
    REG(0x100) = 0;
    REG(0x113c) = 1;
    memcpy(original, mmio, sizeof(mmio));
    CHECK(vdc_hw_apply(&m) == VDC_UNSUPPORTED);
    CHECK(!memcmp(original, mmio, sizeof(mmio)));
    vdc_hw_close();
    /* Respect a foreign matrix written while our filter was active. */
    vdc_test_bind_regs(mmio, 0);
    init_plane(0, 512);
    init_plane(1, 439);
    CHECK(vdc_hw_apply(&m) == VDC_APPLIED);
    REG(0x13c) = 0x777;
    CHECK(vdc_hw_restore() == VDC_DISABLED);
    CHECK(REG(0x13c) == 0x777);
    CHECK(REG(0x1138) == 439);
    vdc_hw_close();
    vdc_test_bind_regs(mmio, 1);
    memcpy(original, mmio, sizeof(mmio));
    CHECK(vdc_hw_apply(&m) == VDC_UNSUPPORTED && !memcmp(original, mmio, sizeof(mmio)));
    vdc_hw_close();
}

static void layout_tests(void) {
    const char original[] =
        "<?xml version=\"1.0\"?><system_settings plugin=\"sound_settings_plugin\"><setting_list id=\"sound_settings\" title=\"msg_sound_display\"><toggle_switch id=\"native_sony\"/></setting_list></system_settings>";
    const char fragment[] =
        "<setting_list id=\"vdc_calibration\" title=\"Calibrazione schermo\"></setting_list>";
    char out[1024], tmp[1024];
    size_t n = vdc_inject_layout(original, sizeof(original) - 1, fragment, sizeof(fragment) - 1,
                                 out, sizeof(out));
    CHECK(n == strlen(original) + strlen(fragment));
    CHECK(strstr(out, "native_sony") != 0);
    CHECK(strstr(out, fragment) != 0);
    CHECK(vdc_inject_layout(out, n, fragment, strlen(fragment), tmp, sizeof(tmp)) == 0);
    CHECK(vdc_inject_layout(original, strlen(original), fragment, strlen(fragment), out, 10) == 0);
    CHECK(vdc_inject_layout(original, 25, fragment, strlen(fragment), out, sizeof(out)) == 0);
    const char foreign[] =
        "<system_settings plugin=\"theme_settings_plugin\"><setting_list id=\"sound_settings\"></setting_list></system_settings>";
    CHECK(vdc_inject_layout(foreign, strlen(foreign), fragment, strlen(fragment), out,
                            sizeof(out)) == 0);
}

static void pattern_tests(void) {
    uint8_t lut[256];
    vdc_gamma_lut(100, lut);
    for (int i = 0; i < 256; i++)
        CHECK(lut[i] == i);
    for (int g = 50; g <= 200; g += 5) {
        vdc_gamma_lut(g, lut);
        CHECK(lut[0] == 0 && lut[255] == 255);
        for (int i = 1; i < 256; i++)
            CHECK(lut[i] >= lut[i - 1]);
        if (g < 100)
            CHECK(lut[128] > 128);
        if (g > 100)
            CHECK(lut[128] < 128);
    }
    CHECK(vdc_gamma_match(100) == 128);
    CHECK(vdc_gamma_match(220) >= 185 && vdc_gamma_match(220) <= 187);
    CHECK(vdc_gamma_match(300) > vdc_gamma_match(220));
}

int main(void) {
    math_tests();
    hw_tests();
    layout_tests();
    pattern_tests();
    printf(
        "PASS: %d checks (matrix, levels, profiles, CSC ownership/rollback, XML injection, gamma preview)\n",
        checks);
    return 0;
}
