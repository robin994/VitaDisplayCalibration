#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/display.h>
#include <vita2d.h>
#include "vdc.h"
#include "patterns.h"

#define C(r, g, b) (0xff000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))
#define BG C(12, 19, 30)
#define PANEL C(23, 34, 48)
#define WHITE C(238, 244, 251)
#define DIM C(153, 176, 194)
#define ACCENT C(79, 211, 197)
#define BLUE C(42, 91, 124)
#define RED C(248, 135, 118)
#define PAGES 3

typedef struct {
    int key;
    const char *name;
    const char *unit;
} Control;

static const Control page0[] = {{VDC_TEMP, "Temperatura", " K"},
                                {VDC_HUE, "Tonalita", " deg"},
                                {VDC_SAT, "Saturazione", "%"},
                                {VDC_TINT, "Tint verde/magenta", ""},
                                {VDC_BLUE_FILTER, "Filtro luce blu", "%"}};
static const Control page1[] = {{VDC_CONTRAST, "Contrasto (gain)", "%"},
                                {VDC_BLACK, "Limite nero", "%"},
                                {VDC_WHITE, "Limite bianco", "%"},
                                {VDC_LIFT, "Sollevamento ombre", "%"},
                                {VDC_RED, "Gain rosso", "%"},
                                {VDC_GREEN, "Gain verde", "%"},
                                {VDC_BLUE, "Gain blu", "%"}};
static const Control page2[] = {{VDC_GAMMA_PREVIEW, "Gamma (solo anteprima)", ""},
                                {VDC_PROFILE, "Profilo", ""},
                                {VDC_INVERT, "Inversione colori", ""}};
static const Control *const pages[] = {page0, page1, page2};
static const int counts[] = {sizeof(page0) / sizeof(*page0), sizeof(page1) / sizeof(*page1),
                             sizeof(page2) / sizeof(*page2)};
static const char *const page_names[] = {"Colore", "Livelli / RGB", "Gamma / profili"};
static const char *const profiles[] = {"Originale", "Naturale", "Caldo",         "Freddo",
                                       "Vivido",    "Notturno", "Personalizzato"};
static const char *const statuses[] = {"Disattivata",     "In attesa",
                                       "CSC applicato",   "Hardware non supportato",
                                       "Errore hardware", "Errore configurazione"};
static const char *const pattern_names[] = {
    "Barre colore",      "Scala grigi", "Ombre / near black", "Alte luci / near white",
    "Gamma / confronto", "Uniformita",  "Gradiente RGB",      "Pixel / nitidezza"};
#define PATTERN_COUNT 8
static VdcConfig cfg;
static vita2d_pgf *font;
static int online, page, selected, pattern, fullscreen, solid, match_gamma = 220;
static int drag_key = -1, drag_value, drag_id = -1, prev_touch, action_error;
static int dirty_lut = -1;
static uint8_t lut[256];

static void rect(int x, int y, int w, int h, unsigned col) {
    if (w > 0 && h > 0)
        vita2d_draw_rectangle(x, y, w, h, col);
}

static void txt(int x, int y, unsigned col, float scale, const char *s) {
    if (font)
        vita2d_pgf_draw_text(font, x, y, col, scale, s);
}

static void gray(int x, int y, int w, int h, int g) {
    rect(x, y, w, h, C(g, g, g));
}

static void refresh(void) {
#ifndef VDC_PREVIEW_ONLY
    VdcConfig next;
    for (int k = 0; k < VDC_KEY_COUNT; k++) {
        int raw = vdcGet(k);
        if (raw < 0 || !vdc_validate_value(k, raw - VDC_VALUE_BIAS)) {
            online = 0;
            return;
        }
        next.values[k] = raw - VDC_VALUE_BIAS;
    }
    cfg = next;
    online = 1;
#else
    online = 0;
#endif
}

static void commit(int key, int value) {
    action_error = 0;
#ifndef VDC_PREVIEW_ONLY
    if (online) {
        if (vdcSet(key, value) < 0)
            action_error = 1;
        refresh();
        return;
    }
#endif
    vdc_set_value(&cfg, key, value);
    cfg.values[VDC_ENABLE] = 0;
}

static void step(int key, int direction, int count) {
    int lo, hi, inc;
    if (vdc_key_range(key, &lo, &hi, &inc) < 0)
        return;
    int v = cfg.values[key] + direction * count * inc;
    if (v < lo)
        v = lo;
    if (v > hi)
        v = hi;
    if (v != cfg.values[key])
        commit(key, v);
}

static void format_value(int key, int v, const char *unit, char *out, size_t cap) {
    if (key == VDC_PROFILE)
        snprintf(out, cap, "%s", profiles[v]);
    else if (key == VDC_INVERT)
        snprintf(out, cap, "%s", v ? "ON" : "OFF");
    else if (key == VDC_GAMMA_PREVIEW)
        snprintf(out, cap, "%d.%02d", v / 100, v % 100);
    else
        snprintf(out, cap, "%d%s", v, unit);
}

static void gamma_lut(void) {
    int gamma = drag_key == VDC_GAMMA_PREVIEW ? drag_value : cfg.values[VDC_GAMMA_PREVIEW];
    if (dirty_lut != gamma) {
        vdc_gamma_lut(gamma, lut);
        dirty_lut = gamma;
    }
}

static void bars(int x, int y, int w, int h) {
    unsigned colors[] = {C(255, 255, 255), C(255, 255, 0), C(0, 255, 255), C(0, 255, 0),
                         C(255, 0, 255),   C(255, 0, 0),   C(0, 0, 255),   C(0, 0, 0)};
    for (int i = 0; i < 8; i++) {
        int a = x + w * i / 8, b = x + w * (i + 1) / 8;
        rect(a, y, b - a, h, colors[i]);
    }
}

static void ramp(int x, int y, int w, int h, int corrected, int channel) {
    for (int i = 0; i < 256; i++) {
        int g = corrected ? lut[i] : i, a = x + w * i / 256, b = x + w * (i + 1) / 256;
        if (channel == 0)
            gray(a, y, b - a, h, g);
        else
            rect(a, y, b - a, h,
                 C(channel == 1 ? g : 0, channel == 2 ? g : 0, channel == 3 ? g : 0));
    }
}

static void steps(int x, int y, int w, int h, int low, int high, int n) {
    for (int i = 0; i < n; i++) {
        int a = x + w * i / n, b = x + w * (i + 1) / n, g = low + (high - low) * i / (n - 1);
        gray(a, y, b - a, h, g);
        if (w >= 600 && n <= 17) {
            char s[8];
            snprintf(s, sizeof(s), "%d", g);
            txt(a + 4, y + h - 8, g > 128 ? BG : WHITE, .6f, s);
        }
    }
}

static void draw_pattern(int p, int x, int y, int w, int h) {
    rect(x, y, w, h, C(0, 0, 0));
    switch (p) {
    case 0:
        bars(x, y, w, h * 2 / 3);
        steps(x, y + h * 2 / 3, w, h - h * 2 / 3, 0, 255, 16);
        break;
    case 1:
        steps(x, y, w, h / 2, 0, 255, 16);
        ramp(x, y + h / 2, w, h - h / 2, 0, 0);
        break;
    case 2:
        steps(x, y, w, h, 0, 32, 17);
        break;
    case 3:
        steps(x, y, w, h, 223, 255, 17);
        break;
    case 4: {
        gamma_lut();
        ramp(x, y, w, h / 4, 0, 0);
        ramp(x, y + h / 4, w, h / 4, 1, 0);
        /* Gamma comparison: 50% black/white bars next to a uniform patch.
           Draw at native pixel pitch only for the full-screen test. */
        int top = y + h / 2;
        int split = x + w / 2;
        int g = vdc_gamma_match(match_gamma);
        int pitch = w >= 900 ? 1 : 2;
        for (int i = x; i < split; i += pitch)
            rect(i, top, pitch, h - h / 2, ((i - x) / pitch) & 1 ? C(255, 255, 255) : C(0, 0, 0));
        gray(split, top, x + w - split, h - h / 2, g);
        break;
    }
    case 5: {
        unsigned colors[] = {C(0, 0, 0),   C(255, 255, 255), C(128, 128, 128),
                             C(255, 0, 0), C(0, 255, 0),     C(0, 0, 255)};
        rect(x, y, w, h, colors[solid]);
        break;
    }
    case 6:
        for (int i = 0; i < 3; i++)
            ramp(x, y + h * i / 3, w, h * (i + 1) / 3 - h * i / 3, 0, i + 1);
        break;
    case 7: {
        int pitch = w >= 900 ? 1 : 2;
        for (int i = x; i < x + w / 2; i += 2 * pitch)
            rect(i, y, pitch, h, C(255, 255, 255));
        for (int i = y; i < y + h; i += 2 * pitch)
            rect(x + w / 2, i, w - w / 2, pitch, C(255, 255, 255));
        break;
    }
    }
}

static void draw_full(void) {
    draw_pattern(pattern, 0, 0, 960, 494);
    rect(0, 494, 960, 50, BG);
    char desc[128];
    if (pattern == 4)
        snprintf(
            desc, sizeof(desc),
            "Gamma target %.2f | alto: originale / LUT anteprima | sinistra / destra: confronto",
            match_gamma / 100.0);
    else
        snprintf(desc, sizeof(desc), "%s | L/R: pattern | X: A/B | O: menu",
                 pattern_names[pattern]);
    txt(12, 524, WHITE, .76f, desc);
}

static void draw_ui(void) {
    rect(0, 0, 960, 544, BG);
    txt(24, 38, ACCENT, 1.05f, "VitaDisplayCalibration");
    txt(24, 61, DIM, .7f, "Pannello visivo  /  0.2 alpha");
    int status = cfg.values[VDC_STATUS];
    txt(620, 36, online ? ACCENT : RED, .82f,
        online ? statuses[status] : "Solo anteprima / kernel assente");
    for (int i = 0; i < PAGES; i++) {
        int x = 24 + i * 194;
        rect(x, 77, 184, 35, i == page ? BLUE : PANEL);
        txt(x + 10, 100, i == page ? WHITE : DIM, .8f, page_names[i]);
    }
    rect(24, 124, 580, 360, PANEL);
    const Control *controls = pages[page];
    for (int i = 0; i < counts[page]; i++) {
        const Control *c = &controls[i];
        int y = 130 + i * 48;
        int lo, hi, inc;
        vdc_key_range(c->key, &lo, &hi, &inc);
        int value = drag_key == c->key ? drag_value : cfg.values[c->key];
        if (selected == i)
            rect(29, y, 570, 46, C(35, 53, 70));
        txt(38, y + 21, WHITE, .77f, c->name);
        char val[48];
        format_value(c->key, value, c->unit, val, sizeof(val));
        int vw = font ? vita2d_pgf_text_width(font, .75f, val) : 0;
        txt(588 - vw, y + 21, ACCENT, .75f, val);
        rect(300, y + 30, 270, 5, C(63, 80, 96));
        int pos = 270 * (value - lo) / (hi - lo);
        rect(300, y + 30, pos, 5, ACCENT);
        rect(296 + pos, y + 25, 8, 15, WHITE);
    }
    if (page == 2) {
        txt(38, 310, DIM, .72f, "Gamma: curva non lineare solo sui pattern.");
        txt(38, 333, DIM, .72f, "Il CSC di sistema non implementa una LUT.");
        txt(38, 356, DIM, .72f, "Profilo Originale = ripristina e disattiva.");
    }
    rect(620, 77, 316, 407, PANEL);
    txt(632, 104, WHITE, .78f, pattern_names[pattern]);
    draw_pattern(pattern, 632, 119, 292, 264);
    txt(632, 410, DIM, .70f, "Tocca il pattern per ingrandire");
    txt(632, 437, WHITE, .74f,
        cfg.values[VDC_ENABLE] ? "X: disattiva correzione" : "X: attiva correzione");
    txt(632, 461, DIM, .70f,
        action_error ? "Errore nel salvataggio/applicazione" : "SELECT: cambia pattern");
    txt(24, 513, DIM, .72f,
        "L/R scheda   D-pad / touch slider   X A/B   TRIANGOLO reset   O pattern   START esci");
}

static int touch_value(int key, int x) {
    int lo, hi, inc;
    vdc_key_range(key, &lo, &hi, &inc);
    int dx = x - 300;
    if (dx < 0)
        dx = 0;
    if (dx > 270)
        dx = 270;
    int index = (dx * ((hi - lo) / inc) + 135) / 270;
    return lo + index * inc;
}

static void touch_input(void) {
    SceTouchData t;
    int pressed = sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1) > 0 && t.reportNum > 0;
    if (pressed) {
        unsigned idx = 0;
        if (drag_id >= 0) {
            for (idx = 0; idx < t.reportNum; idx++)
                if (t.report[idx].id == drag_id)
                    break;
            if (idx == t.reportNum) {
                commit(drag_key, drag_value);
                drag_key = drag_id = -1;
                prev_touch = 1;
                return;
            }
        }
        int x = t.report[idx].x / 2, y = t.report[idx].y / 2;
        if (!prev_touch && fullscreen) {
            fullscreen = 0;
        } else if (!prev_touch && y >= 77 && y < 112 && x >= 24 && x < 606) {
            page = (x - 24) / 194;
            if (page >= PAGES)
                page = PAGES - 1;
            selected = 0;
        } else if (!prev_touch && x >= 620 && x <= 936 && y >= 77 && y <= 484) {
            fullscreen = 1;
        } else if (!prev_touch && x >= 300 && x <= 580 && y >= 130 && y < 130 + counts[page] * 48) {
            selected = (y - 130) / 48;
            drag_key = pages[page][selected].key;
            drag_id = t.report[idx].id;
            drag_value = touch_value(drag_key, x);
        } else if (drag_key >= 0)
            drag_value = touch_value(drag_key, x);
    } else if (drag_key >= 0) {
        commit(drag_key, drag_value);
        drag_key = drag_id = -1;
    }
    prev_touch = pressed;
}

int main(void) {
    vdc_defaults(&cfg);
    refresh();
    if (vita2d_init_advanced_with_msaa(4 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE) < 0)
        return 1;
    font = vita2d_load_default_pgf();
    vita2d_set_clear_color(BG);
    vita2d_set_vblank_wait(1);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    uint32_t prev = 0;
    int tick = 0;
    while (1) {
        SceCtrlData pad = {0};
        sceCtrlPeekBufferPositive(0, &pad, 1);
        uint32_t down = pad.buttons & ~prev;
        prev = pad.buttons;
        if (down & SCE_CTRL_START)
            break;
        if (down & SCE_CTRL_CROSS) {
            if (online)
                commit(VDC_ENABLE, !cfg.values[VDC_ENABLE]);
        }
        if (down & SCE_CTRL_TRIANGLE)
            commit(VDC_PROFILE, VDC_ORIGINAL);
        if (down & SCE_CTRL_CIRCLE) {
            fullscreen = !fullscreen;
            drag_key = drag_id = -1;
        }
        if (down & SCE_CTRL_SELECT)
            pattern = (pattern + 1) % PATTERN_COUNT;
        if (fullscreen) {
            if (down & SCE_CTRL_LTRIGGER)
                pattern = (pattern + PATTERN_COUNT - 1) % PATTERN_COUNT;
            if (down & SCE_CTRL_RTRIGGER)
                pattern = (pattern + 1) % PATTERN_COUNT;
            if (pattern == 5) {
                if (down & SCE_CTRL_LEFT)
                    solid = (solid + 5) % 6;
                if (down & SCE_CTRL_RIGHT)
                    solid = (solid + 1) % 6;
            }
            if (pattern == 4) {
                if (down & SCE_CTRL_LEFT && match_gamma > 100)
                    match_gamma -= 5;
                if (down & SCE_CTRL_RIGHT && match_gamma < 300)
                    match_gamma += 5;
            }
        } else if (drag_key < 0) {
            if (down & SCE_CTRL_LTRIGGER) {
                page = (page + PAGES - 1) % PAGES;
                selected = 0;
            }
            if (down & SCE_CTRL_RTRIGGER) {
                page = (page + 1) % PAGES;
                selected = 0;
            }
            if (down & SCE_CTRL_UP)
                selected = (selected + counts[page] - 1) % counts[page];
            if (down & SCE_CTRL_DOWN)
                selected = (selected + 1) % counts[page];
            if (down & SCE_CTRL_LEFT)
                step(pages[page][selected].key, -1, 1);
            if (down & SCE_CTRL_RIGHT)
                step(pages[page][selected].key, 1, 1);
        }
        touch_input();
        if (++tick >= 60 && drag_key < 0) {
            tick = 0;
            refresh();
        }
        vita2d_start_drawing();
        vita2d_clear_screen();
        if (fullscreen)
            draw_full();
        else
            draw_ui();
        vita2d_end_drawing();
        vita2d_swap_buffers();
    }
    vita2d_wait_rendering_done();
    if (font)
        vita2d_free_pgf(font);
    vita2d_fini();
    sceKernelExitProcess(0);
    return 0;
}
