/* Experimental, independent panel driver path. No maximum-brightness
 * override, no OLED voltage/gamma table edits, no direct SPI/PWM MMIO. */
#include <psp2kern/kernel/sysroot.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/display.h>
#include <taihen.h>
#include "brightness.h"
#include "power_lifecycle.h"

int module_get_export_func(SceUID pid, const char *name, uint32_t library, uint32_t function,
                           uintptr_t *address);
int module_get_offset(SceUID pid, SceUID modid, int segidx, size_t offset, uintptr_t *address);

static int (*panel_get)(void);
static int (*panel_set)(unsigned int);
static int panel_lcd, original_level, owned_mode;
static SceUID injection = -1;
static const volatile uint8_t *table;
static uint8_t curve[VDC_LCD_LEVELS];

int vdc_panel_active(void) {
    uint32_t epoch = vdc_power_snapshot();
    if (VDC_POWER_PHASE(epoch) != VDC_POWER_ACTIVE || ksceDisplayGetPrimaryHead() != 0)
        return 0;
    int before = ksceDisplayGetVcountInternal(0);
    if (before < 0)
        return 0;
    ksceKernelDelayThread(35000);
    if (vdc_power_snapshot() != epoch)
        return 0;
    int after = ksceDisplayGetVcountInternal(0);
    return after >= 0 && before != after && ksceDisplayGetPrimaryHead() == 0 &&
           vdc_power_snapshot() == epoch;
}

static int resolve_panel(tai_module_info_t *info) {
    tai_module_info_t oled = {0}, lcd = {0};
    oled.size = sizeof(oled);
    lcd.size = sizeof(lcd);
    int l = taiGetModuleInfoForKernel(KERNEL_PID, "SceLcd", &lcd) >= 0;
    int o = taiGetModuleInfoForKernel(KERNEL_PID, "SceOled", &oled) >= 0;
    /* Module presence must identify one panel unambiguously. */
    if (l == o)
        return -1;
    const char *name = l ? "SceLcd" : "SceOled";
    uintptr_t get = 0, set = 0;
    if (module_get_export_func(KERNEL_PID, name, TAI_ANY_LIBRARY, l ? 0x3A6D6AC3u : 0x43EF811Au,
                               &get) < 0 ||
        module_get_export_func(KERNEL_PID, name, TAI_ANY_LIBRARY, l ? 0x581D3A87u : 0xF9624C47u,
                               &set) < 0 ||
        !get || !set)
        return -1;
    panel_get = (int (*)(void))get;
    panel_set = (int (*)(unsigned int))set;
    panel_lcd = l;
    *info = l ? lcd : oled;
    return 0;
}

static int restore(void) {
    if (!owned_mode)
        return VDC_DISABLED;
    if (!vdc_panel_active())
        return vdc_power_active() ? VDC_HW_ERROR : VDC_BRIGHTNESS_DEFERRED;
    if (!vdc_power_active())
        return VDC_BRIGHTNESS_DEFERRED;
    int raw = panel_get();
    if (raw < 1 || raw > 65536)
        return VDC_HW_ERROR;
    if (owned_mode == VDC_BRIGHTNESS_DIM) {
        /* A user/driver brightness change supersedes our transient request. */
        if (!vdc_power_active())
            return VDC_BRIGHTNESS_DEFERRED;
        if (raw == 1 && (panel_set((unsigned)original_level) < 0 || panel_get() != original_level))
            return VDC_HW_ERROR;
    } else {
        for (unsigned i = 0; i < VDC_LCD_LEVELS; i++)
            if (table[i] != curve[i])
                return VDC_UNSUPPORTED;
        if (taiInjectReleaseForKernel(injection) < 0)
            return VDC_HW_ERROR;
        injection = -1;
        owned_mode = 0;
        /* Do not turn the panel on if the driver reported an off level. */
        if (!vdc_power_active())
            return VDC_BRIGHTNESS_DEFERRED;
        return panel_set((unsigned)raw) < 0 ? VDC_HW_ERROR : VDC_DISABLED;
    }
    owned_mode = 0;
    return VDC_DISABLED;
}

int vdc_brightness_owned(void) {
    return owned_mode != 0;
}

int vdc_brightness_apply(int mode) {
    if (!vdc_power_active())
        return VDC_BRIGHTNESS_DEFERRED;
    int rc = restore();
    if (rc != VDC_DISABLED || mode == VDC_BRIGHTNESS_STOCK)
        return rc;
    if (!vdc_panel_active())
        return vdc_power_active() ? VDC_HW_ERROR : VDC_BRIGHTNESS_DEFERRED;
    tai_module_info_t info;
    if (resolve_panel(&info) < 0)
        return VDC_UNSUPPORTED;
    if (!vdc_power_active())
        return VDC_BRIGHTNESS_DEFERRED;
    int raw = panel_get();
    if (raw < 2 || raw > 65536)
        return VDC_UNSUPPORTED;
    original_level = raw;
    if (mode == VDC_BRIGHTNESS_DIM) {
        /* Native inactivity-dim sentinel: stock panel-defined luminance.
         * On LCD the extended curve is the meaningful below-minimum path. */
        if (panel_lcd)
            return VDC_UNSUPPORTED;
        if (!vdc_power_active())
            return VDC_BRIGHTNESS_DEFERRED;
        owned_mode = mode;
        if (panel_set(1) < 0 || panel_get() != 1) {
            (void)restore();
            return VDC_HW_ERROR;
        }
        return VDC_APPLIED;
    }
    if (mode != VDC_BRIGHTNESS_LCD_CURVE || !panel_lcd)
        return VDC_UNSUPPORTED;
    unsigned fw = (unsigned)ksceKernelSysrootGetSystemSwVersion() >> 16, off;
    switch (fw) {
    case 0x360:
        off = 0x1B00;
        break;
    case 0x365:
    case 0x367:
    case 0x368:
    case 0x369:
    case 0x370:
    case 0x371:
    case 0x372:
    case 0x373:
    case 0x374:
        off = 0x1B48;
        break;
    default:
        return VDC_UNSUPPORTED;
    }
    /* taiHEN resolves module information on the running firmware. The
     * ModulemgrForKernel library/function NIDs changed at firmware 3.63.
     * Do not add a direct firmware-specific import to the boot module. */
    uintptr_t begin = 0, end = 0;
    if (module_get_offset(KERNEL_PID, info.modid, 0, off, &begin) < 0 ||
        module_get_offset(KERNEL_PID, info.modid, 0, off + VDC_LCD_LEVELS, &end) < 0 || !begin ||
        end != begin + VDC_LCD_LEVELS)
        return VDC_UNSUPPORTED;
    table = (const volatile uint8_t *)begin;
    uint8_t found[VDC_LCD_LEVELS];
    for (unsigned i = 0; i < VDC_LCD_LEVELS; i++)
        found[i] = table[i];
    if (!vdc_lcd_stock(found))
        return VDC_UNSUPPORTED;
    vdc_lcd_curve(curve);
    if (!vdc_power_active())
        return VDC_BRIGHTNESS_DEFERRED;
    injection = taiInjectDataForKernel(KERNEL_PID, info.modid, 0, off, curve, sizeof(curve));
    if (injection < 0)
        return VDC_HW_ERROR;
    owned_mode = mode;
    for (unsigned i = 0; i < VDC_LCD_LEVELS; i++)
        if (table[i] != curve[i])
            return VDC_HW_ERROR;
    if (!vdc_power_active())
        return VDC_BRIGHTNESS_DEFERRED;
    if (panel_set((unsigned)raw) < 0) {
        (void)restore();
        return VDC_HW_ERROR;
    }
    return VDC_APPLIED;
}
