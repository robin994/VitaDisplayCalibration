#include <stdint.h>
#include <stddef.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/appmgr.h>
#include <psp2/registrymgr.h>
#include <psp2/system_param.h>
#ifdef VDC_MENU_DIAGNOSTIC
#include <psp2/io/fcntl.h>
#endif
#include <taihen.h>
#include "vdc.h"
#include "layout.h"
#include "menu_locale.h"
#ifdef VDC_SUITE
#include "suite.h"
#include "power_lifecycle.h"
#endif
#ifdef VDC_BOOT_READ_PROBE
#include "boot_read.h"
#endif
#ifdef VDC_BOOT_AUTO
#include "boot_auto.h"
#include "boot_ready.h"
#include "quick_menu_visibility.h"
#endif
#ifdef VDC_USER_PERSIST
#include "user_persist.h"
#endif

#define CATEGORY "/CONFIG/VDC"
#define SETTINGS_CORE "vs0:app/NPXS10015/system_settings_core.suprx"
static char xml_buffer[96 * 1024];
static SceUID hook_ids[6] = {-1, -1, -1, -1, -1, -1};
static tai_hook_ref_t refs[6];
static SceUID core_id = -1;
static int ready;
static const char *const keys[VDC_KEY_COUNT] = {
    "enable", "temp",  "hue",  "sat",           "contrast", "red",
    "green",  "blue",  "tint", "bluefilter",    "profile",  "status",
    "black",  "white", "lift", "gamma_preview", "invert"};

typedef struct {
    int size;
    const char *name;
    int type;
    int unk;
} KeysInfo;
#ifdef VDC_MENU_DIAGNOSTIC
/* Test the actual Settings callbacks independently of all kernel syscalls,
 * CSC registers, file-backed configuration and display callbacks. */
#ifndef VDC_KERNEL_DIAGNOSTIC
static VdcConfig diagnostic_config;
#endif
/* GCC emits a memcpy for aggregate initialization even in freestanding
 * mode. Use the user-mode clib export, not a kernel import. */
void *memcpy(void *dst, const void *src, size_t len) {
    return sceClibMemcpy(dst, src, (SceSize)len);
}

static void trace(const char *event, int a, int b) {
    char line[128];
    int n = sceClibSnprintf(line, sizeof(line), "VDC diag %s %d %d\n", event, a, b);
    if (n <= 0 || n >= (int)sizeof(line))
        return;
    SceUID fd =
        sceIoOpen("ux0:data/vdc-diagnostic.log", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd >= 0) {
        sceIoWrite(fd, line, n);
        sceIoClose(fd);
    }
}
#ifdef VDC_IFTU_PROBE
static int probe_logged;

static void log_probe(int state) {
    if (probe_logged || state < VDC_VALUE_BIAS + 2 || state > VDC_VALUE_BIAS + 3)
        return;
    uint32_t data[VDC_PROBE_WORDS];
    for (int i = 0; i < VDC_PROBE_WORDS; i++) {
        int lo = vdcGet(VDC_PROBE_WORD_BASE + 2 * i), hi = vdcGet(VDC_PROBE_WORD_BASE + 2 * i + 1);
        if (lo < VDC_VALUE_BIAS || lo > VDC_VALUE_BIAS + 65535 || hi < VDC_VALUE_BIAS ||
            hi > VDC_VALUE_BIAS + 65535)
            return;
        data[i] = (uint32_t)(lo - VDC_VALUE_BIAS) | ((uint32_t)(hi - VDC_VALUE_BIAS) << 16);
    }
    trace("probe_begin", state - VDC_VALUE_BIAS, VDC_PROBE_WORDS);
    for (int i = 0; i < VDC_PROBE_WORDS; i++)
        trace("probe_word", i, (int32_t)data[i]);
    trace("probe_end", (int32_t)data[0], (int32_t)data[1]);
    probe_logged = 1;
}
#endif
static int backend_get(int key) {
#ifdef VDC_BOOT_AUTO
    if (key == VDC_QM_VISIBLE)
        return VDC_VALUE_BIAS + (vdc_qm_visible() == 1);
#endif
#ifdef VDC_BOOT_AUTO
    if (key == VDC_AUTO_READY_STATUS) {
        static int previous = -1;
        int result = vdcGet(key);
        if (result != previous) {
            trace("boot_ready_status", result - VDC_VALUE_BIAS,
                  vdcGet(VDC_AUTO_READY_SAMPLES) - VDC_VALUE_BIAS);
            previous = result;
        }
        return result;
    }
    if (key == VDC_AUTO_STATUS) {
        static int previous = -1;
        int result = vdcGet(key);
        if (result != previous) {
            trace("auto_status", result - VDC_VALUE_BIAS, 0);
            previous = result;
        }
        return result;
    }
#endif
#ifdef VDC_BOOT_READ_PROBE
    if (key == VDC_BOOT_READ_STATUS) {
        static int previous = -1;
        int result = vdcGet(key);
        if (result >= VDC_VALUE_BIAS && result != previous) {
            int status = result - VDC_VALUE_BIAS;
            trace("boot_read_status", status, vdcGet(VDC_BOOT_READ_SLOT) - VDC_VALUE_BIAS);
            if (status == VDC_READ_OK || status == VDC_READ_ERROR) {
                trace("boot_read_sequence", vdcGet(VDC_BOOT_READ_SEQUENCE_LO) - VDC_VALUE_BIAS,
                      vdcGet(VDC_BOOT_READ_SEQUENCE_HI) - VDC_VALUE_BIAS);
                trace("boot_read_a", vdcGet(VDC_BOOT_READ_A_LO) - VDC_VALUE_BIAS,
                      vdcGet(VDC_BOOT_READ_A_HI) - VDC_VALUE_BIAS);
                trace("boot_read_b", vdcGet(VDC_BOOT_READ_B_LO) - VDC_VALUE_BIAS,
                      vdcGet(VDC_BOOT_READ_B_HI) - VDC_VALUE_BIAS);
            }
            previous = result;
        }
        return result;
    }
#endif
#ifdef VDC_IFTU_LIVE
    if (key == VDC_STATUS) {
        static int previous = -1, previous_reason = -1;
        int state = vdcGet(key), reason = vdcGet(VDC_LIVE_REASON_KEY);
#ifdef VDC_SUITE
        static int previous_power = -1, previous_generation = -1;
        int phase = vdcGet(VDC_POWER_STATUS_KEY), generation = vdcGet(VDC_POWER_GENERATION_KEY);
        if (phase != previous_power || generation != previous_generation) {
            trace("power_lifecycle", phase - VDC_VALUE_BIAS, generation - VDC_VALUE_BIAS);
            trace("power_resumes", vdcGet(VDC_POWER_RESUMES_KEY) - VDC_VALUE_BIAS, 0);
            previous_power = phase;
            previous_generation = generation;
        }
#endif
        if (previous != state || previous_reason != reason) {
            trace("live_status", state - VDC_VALUE_BIAS, reason - VDC_VALUE_BIAS);
            previous = state;
            previous_reason = reason;
        }
        return state;
    }
#endif
#ifdef VDC_IFTU_PROBE
    if (key == VDC_DIAG_PROBE_KEY) {
        int state = vdcGet(key);
        log_probe(state);
        return state;
    }
#endif
#ifdef VDC_USER_PERSIST
    return vdc_user_get(key);
#elif defined(VDC_KERNEL_DIAGNOSTIC)
    return vdcGet(key);
#else
    if (key < 0 || key >= VDC_KEY_COUNT)
        return -1;
    return VDC_VALUE_BIAS + diagnostic_config.values[key];
#endif
}

static int backend_set(int key, int value) {
#ifdef VDC_BOOT_AUTO
    if (key == VDC_QM_VISIBLE) {
        int rc = vdc_qm_set_visible(value);
        trace("quick_menu_visible", value, rc);
        /* Like other native Settings writes, do not propagate an I/O failure
         * into SceSettings. The next read returns actual persisted state. */
        return 0;
    }
#endif
#ifdef VDC_BOOT_AUTO
    if (key == VDC_AUTO_STATUS || key == VDC_AUTO_READY_STATUS)
        return 0;
#endif
#ifdef VDC_BOOT_READ_PROBE
    if (key == VDC_BOOT_READ_STATUS)
        return 0;
#endif
    trace("set_enter", key, value);
#ifdef VDC_IFTU_PROBE
    if (key == VDC_DIAG_PROBE_KEY) {
        if (value == 1)
            probe_logged = 0;
        int ret = vdcSet(key, value);
        trace("set_exit", key, ret);
        return ret;
    }
#endif
#ifdef VDC_USER_PERSIST
    int ret = vdc_user_set(key, value);
#elif defined(VDC_KERNEL_DIAGNOSTIC)
    int ret = vdcSet(key, value);
#else
    int ret = (key == VDC_ENABLE || key == VDC_INVERT)
                  ? -1
                  : vdc_set_value(&diagnostic_config, key, value);
#endif
    trace("set_exit", key, ret);
    return ret;
}
#else
#define backend_get vdcGet
#define backend_set vdcSet
#define trace(event, a, b) ((void)0)
#endif
static int key_index(const char *name) {
    if (!name)
        return -1;
#ifdef VDC_BOOT_AUTO
    if (!sceClibStrcmp(name, "quick_menu_visible"))
        return VDC_QM_VISIBLE;
    if (!sceClibStrcmp(name, "startup_status"))
        return VDC_AUTO_STATUS;
    if (!sceClibStrcmp(name, "startup_ready"))
        return VDC_AUTO_READY_STATUS;
#endif
#ifdef VDC_BOOT_READ_PROBE
    if (!sceClibStrcmp(name, "boot_read_status"))
        return VDC_BOOT_READ_STATUS;
#endif
#ifdef VDC_SUITE
    if (!sceClibStrcmp(name, "brightness_mode"))
        return VDC_BRIGHTNESS_MODE;
    if (!sceClibStrcmp(name, "brightness_status"))
        return VDC_BRIGHTNESS_STATUS;
    if (!sceClibStrcmp(name, "saved_brightness"))
        return VDC_SAVED_BRIGHTNESS;
#endif
#ifdef VDC_IFTU_PROBE
    if (!sceClibStrcmp(name, "probe_test"))
        return VDC_DIAG_PROBE_KEY;
#endif
#ifdef VDC_KERNEL_DIAGNOSTIC
    if (!sceClibStrcmp(name, "save_test"))
        return VDC_DIAG_SAVE_KEY;
#endif
    for (int i = 0; i < VDC_KEY_COUNT; i++)
        if (!sceClibStrcmp(name, keys[i]))
            return i;
    return -1;
}

static int ours(const char *cat) {
    return cat && !sceClibStrcmp(cat, CATEGORY);
}

static int reg_get(const char *cat, const char *name, int *value) {
    if (ours(cat)) {
        if (name && value && !sceClibStrcmp(name, "visual")) {
            *value = 0;
            return 0;
        }
        int key = key_index(name);
        if (key < 0 || !value)
            return -1;
        int ret = backend_get(key);
        if (ret < 0)
            return ret;
        *value = ret - VDC_VALUE_BIAS;
        return 0;
    }
    return TAI_CONTINUE(int, refs[3], cat, name, value);
}

static int reg_set(const char *cat, const char *name, int value) {
    if (ours(cat)) {
        if (name && !sceClibStrcmp(name, "visual")) {
#ifdef VDC_MENU_DIAGNOSTIC
            return -1;
#else
            if (value == 0)
                return 0;
            if (value == 1)
                return sceAppMgrLaunchAppByName(0x60000, "VDCAL0001", 0);
            return -1;
#endif
        }
        int key = key_index(name);
        return key >= 0 ? backend_set(key, value) : -1;
    }
    return TAI_CONTINUE(int, refs[4], cat, name, value);
}

static int reg_info(const char *cat, KeysInfo *info, int unk) {
    if (ours(cat)) {
        if (!info)
            return -1;
        info->type = 0x00040000;
        return 0;
    }
    return TAI_CONTINUE(int, refs[5], cat, info, unk);
}

static int xml_load(int a1, void *buf, int size, int a4) {
    if (ready && buf && size > 0 && buf != xml_buffer) {
        int language = SCE_SYSTEM_PARAM_LANG_ENGLISH_US;
        if (sceRegMgrGetKeyInt("/CONFIG/SYSTEM", "language", &language) < 0)
            language = SCE_SYSTEM_PARAM_LANG_ENGLISH_US;
        size_t length;
        const char *fragment = vdc_menu_fragment(language, &length);
        size_t n =
            vdc_inject_layout(buf, (size_t)size, fragment, length, xml_buffer, sizeof(xml_buffer));
        if (n) {
            trace("menu_language", language, (int)length);
            trace("xml_injected", size, (int)n);
            buf = xml_buffer;
            size = (int)n;
        }
    }
    return TAI_CONTINUE(int, refs[2], a1, buf, size, a4);
}

static void release(int i) {
    if (hook_ids[i] >= 0) {
        taiHookRelease(hook_ids[i], refs[i]);
        hook_ids[i] = -1;
    }
}

static void detach(void) {
    ready = 0;
    for (int i = 5; i >= 2; i--)
        release(i);
    core_id = -1;
}

static int attach(SceUID id) {
    if (ready && core_id == id)
        return 0;
    detach();
    core_id = id;
    hook_ids[3] =
        taiHookFunctionImport(&refs[3], "SceSystemSettingsCore", 0xC436F916, 0x16DDF3DC, reg_get);
    hook_ids[4] =
        taiHookFunctionImport(&refs[4], "SceSystemSettingsCore", 0xC436F916, 0xD72EA399, reg_set);
    hook_ids[5] =
        taiHookFunctionImport(&refs[5], "SceSystemSettingsCore", 0xC436F916, 0x58421DD1, reg_info);
    hook_ids[2] = taiHookFunctionImport(&refs[2], "SceSettings", 0x3D643CE8, 0x19FE55A8, xml_load);
    for (int i = 2; i < 6; i++)
        trace("hook", i, hook_ids[i]);
    for (int i = 2; i < 6; i++)
        if (hook_ids[i] < 0) {
            detach();
            return -1;
        }
    /* Fail closed if the kernel module is not responding. */
    if (backend_get(VDC_STATUS) < 0) {
        detach();
        return -1;
    }
#ifdef VDC_USER_PERSIST
    if (vdc_user_restore() < 0) {
        detach();
        return -1;
    }
#endif
    ready = 1;
    return 0;
}

static SceUID load_start(char *path, SceSize args, void *argp, int flags, SceKernelLMOption *opt,
                         int *status) {
    SceUID r = TAI_CONTINUE(SceUID, refs[0], path, args, argp, flags, opt, status);
    if (r >= 0 && path && !sceClibStrcmp(path, SETTINGS_CORE))
        attach(r);
    return r;
}

static int stop_unload(SceUID id, SceSize args, void *argp, int flags, SceKernelULMOption *opt,
                       int *status) {
    if (id == core_id)
        detach();
    return TAI_CONTINUE(int, refs[1], id, args, argp, flags, opt, status);
}

int module_start(SceSize argc, const void *args);
int _start(SceSize argc, const void *args) __attribute__((weak, alias("module_start")));

int module_start(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
#ifdef VDC_MENU_DIAGNOSTIC
#ifdef VDC_USER_PERSIST
#ifdef VDC_SUITE
    trace("suite_start", 0, 0);
#endif
    if (vdc_user_init() < 0)
        return SCE_KERNEL_START_FAILED;
#if defined(VDC_IFTU_LEVELS)
    trace("start_iftu_levels", 0, 0);
#elif defined(VDC_IFTU_LIVE)
    trace("start_iftu_live", 0, 0);
#elif defined(VDC_IFTU_PROBE)
#ifdef VDC_IFTU_PULSE
    trace("start_iftu_pulse", 0, 0);
#else
    trace("start_iftu_probe", 0, 0);
#endif
#else
    trace("start_user_persist", 0, 0);
#endif
#elif defined(VDC_KERNEL_DIAGNOSTIC)
    trace("start_kernel_test", 0, 0);
#else
    vdc_defaults(&diagnostic_config);
    trace("start_ram_only", 0, 0);
#endif
#endif
    hook_ids[0] =
        taiHookFunctionImport(&refs[0], "SceSettings", 0xCAE9ACE6, 0x2DCC4AFA, load_start);
    hook_ids[1] =
        taiHookFunctionImport(&refs[1], "SceSettings", 0xCAE9ACE6, 0x2415F8A4, stop_unload);
#ifdef VDC_SUITE
    trace("suite_loader_hooks", hook_ids[0], hook_ids[1]);
#endif
    if (hook_ids[0] < 0 || hook_ids[1] < 0) {
        release(0);
        release(1);
#ifdef VDC_USER_PERSIST
        vdc_user_fini();
#endif
        return SCE_KERNEL_START_FAILED;
    }
    tai_module_info_t info;
    sceClibMemset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (taiGetModuleInfo("SceSystemSettingsCore", &info) >= 0)
        attach(info.modid);
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    detach();
    release(1);
    release(0);
#ifdef VDC_USER_PERSIST
    vdc_user_fini();
#endif
    return SCE_KERNEL_STOP_SUCCESS;
}
