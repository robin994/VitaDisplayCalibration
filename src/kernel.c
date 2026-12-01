#include <stddef.h>
#include <stdint.h>
#include <psp2kern/display.h>
#include <psp2kern/io/fcntl.h>
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysroot.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/registrymgr.h>
#include "vdc.h"
#include "iftu_backend.h"

#define CONFIG_MAGIC 0x31434456u /* VDC1 */
#define CONFIG_VERSION 2u
#define ERR_BAD_ARG (-1)
#define ERR_IO (-2)
#define ERR_ACCESS (-3)
static const char *const paths[2] = {"ur0:tai/displaycalibration.a.cfg",
                                     "ur0:tai/displaycalibration.b.cfg"};

typedef struct {
    uint32_t magic, version, sequence;
    VdcConfig cfg;
    uint32_t checksum;
} Record;

typedef struct {
    uint32_t magic, version, sequence;
    int32_t values[12];
    uint32_t checksum;
} RecordV1;

static VdcConfig cfg;
static VdcMatrix matrix;
static uint32_t sequence;
static int slot = -1;
static SceUID mutex = -1, thread = -1;
static volatile int stop_worker;
static int shutting_down;
static int worker_failed;
static int registered;
static int dirty;
static int changed;
static int frames;
static int invert_owned, native_invert = -1;

static int owned(void) {
    return vdc_hw_owned() || invert_owned;
}

/* Inversion is relative to the stock accessibility setting. Never change
 * the registry; when bypassing, restore the current stock preference. */
static int apply_invert(int enable) {
    if (!enable && !invert_owned)
        return 0;
    int current;
    if (ksceRegMgrGetKeyInt("/CONFIG/ACCESSIBILITY", "invert_color", &current) < 0 ||
        (current != 0 && current != 1))
        return -1;
    if (ksceDisplayGetPrimaryHead() != 0)
        return -1;
    if (enable && invert_owned && current == native_invert)
        return 0;
    if (ksceDisplaySetInvertColors(0, enable ? !current : current) < 0)
        return -1;
    invert_owned = enable;
    native_invert = current;
    return 0;
}

static int authorized(void) {
    char title[32] = {0};
    const char expected[] = "NPXS10015", visual[] = "VDCAL0001";
    if (ksceKernelSysrootGetProcessTitleId(ksceKernelGetProcessId(), title, sizeof(title)) < 0)
        return 0;
    int a = 1, b = 1;
    for (unsigned i = 0; i < sizeof(expected); i++) {
        if (title[i] != expected[i])
            a = 0;
        if (title[i] != visual[i])
            b = 0;
    }
    return a || b;
}

static uint32_t checksum_bytes(const void *r, unsigned len) {
    uint32_t hash = 2166136261u;
    const unsigned char *p = (const unsigned char *)r;
    for (unsigned i = 0; i < len; i++)
        hash = (hash ^ p[i]) * 16777619u;
    return hash;
}

static uint32_t checksum(const Record *r) {
    return checksum_bytes(r, offsetof(Record, checksum));
}

static int load_record(int i, Record *r) {
    SceUID fd = ksceIoOpen(paths[i], SCE_O_RDONLY, 0);
    if (fd < 0)
        return 0;

    union {
        Record current;
        RecordV1 old;
    } raw;

    int n = ksceIoRead(fd, &raw, sizeof(raw));
    uint8_t extra;
    int tail = ksceIoRead(fd, &extra, 1);
    ksceIoClose(fd);
    if (tail != 0)
        return 0;
    if (n == (int)sizeof(RecordV1) && raw.old.magic == CONFIG_MAGIC && raw.old.version == 1 &&
        raw.old.checksum == checksum_bytes(&raw.old, offsetof(RecordV1, checksum))) {
        r->magic = CONFIG_MAGIC;
        r->version = CONFIG_VERSION;
        r->sequence = raw.old.sequence;
        vdc_defaults(&r->cfg);
        for (int k = 0; k < 12; k++)
            r->cfg.values[k] = raw.old.values[k];
        r->checksum = checksum(r);
    } else if (n == (int)sizeof(Record))
        *r = raw.current;
    else
        return 0;
    return r->magic == CONFIG_MAGIC && r->version == CONFIG_VERSION && r->checksum == checksum(r) &&
           vdc_config_valid(&r->cfg) && !r->cfg.values[VDC_ENABLE] &&
           r->cfg.values[VDC_STATUS] == VDC_DISABLED;
}

static void load(void) {
    Record a, b;
    int va = load_record(0, &a), vb = load_record(1, &b);
    vdc_defaults(&cfg);
    if (va || vb) {
        const Record *r;
        slot = vb && (!va || (int32_t)(b.sequence - a.sequence) > 0) ? 1 : 0;
        r = slot ? &b : &a;
        cfg = r->cfg;
        sequence = r->sequence;
    }
    /* Experimental hardware preview is deliberately never enabled at boot. */
    cfg.values[VDC_ENABLE] = 0;
    cfg.values[VDC_STATUS] = VDC_DISABLED;
    vdc_matrix(&cfg, &matrix);
}

static int save(const VdcConfig *value) {
    Record r = {0};
    r.magic = CONFIG_MAGIC;
    r.version = CONFIG_VERSION;
    r.sequence = sequence + 1;
    r.cfg = *value;
    r.cfg.values[VDC_ENABLE] = 0;
    r.cfg.values[VDC_STATUS] = VDC_DISABLED;
    r.checksum = checksum(&r);
    int target = slot == 0 ? 1 : 0;
    SceUID fd = ksceIoOpen(paths[target], SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0600);
    if (fd < 0)
        return ERR_IO;
    int n = ksceIoWrite(fd, &r, sizeof(r));
    int close_result = ksceIoClose(fd);
    if (n != (int)sizeof(r) || close_result < 0)
        return ERR_IO;
    Record verify;
    if (!load_record(target, &verify) || verify.sequence != r.sequence ||
        verify.checksum != r.checksum)
        return ERR_IO;
    sequence = r.sequence;
    slot = target;
    return 0;
}

int vdcGet(int key) {
    int state, result = ERR_BAD_ARG;
    ENTER_SYSCALL(state);
    if (!authorized())
        result = ERR_ACCESS;
    else if (key >= 0 && key < VDC_KEY_COUNT && ksceKernelLockMutex(mutex, 1, 0) >= 0) {
        result = VDC_VALUE_BIAS + cfg.values[key];
        ksceKernelUnlockMutex(mutex, 1);
    }
    EXIT_SYSCALL(state);
    return result;
}

int vdcSet(int key, int value) {
    int state, result = ERR_BAD_ARG;
    ENTER_SYSCALL(state);
    if (!authorized())
        result = ERR_ACCESS;
    else if (key != VDC_STATUS && vdc_validate_value(key, value) &&
             ksceKernelLockMutex(mutex, 1, 0) >= 0) {
        if (shutting_down || (key == VDC_ENABLE && value && worker_failed)) {
            ksceKernelUnlockMutex(mutex, 1);
            EXIT_SYSCALL(state);
            return ERR_ACCESS;
        }
        VdcConfig next = cfg;
        result = vdc_set_value(&next, key, value);
        if (result == 0 && key != VDC_ENABLE) {
            /* The last good slot survives a partial write or sudden shutdown. */
            result = save(&next);
        }
        if (result == 0) {
            cfg = next;
            vdc_matrix(&cfg, &matrix);
            cfg.values[VDC_STATUS] = cfg.values[VDC_ENABLE] || owned() ? VDC_PENDING : VDC_DISABLED;
            changed = 1;
            dirty = 1;
        } else if (result == ERR_IO)
            cfg.values[VDC_STATUS] = VDC_CONFIG_ERROR;
        ksceKernelUnlockMutex(mutex, 1);
    }
    EXIT_SYSCALL(state);
    return result;
}

static int vblank(int id, int count, int arg, void *data) {
    (void)id;
    (void)arg;
    (void)data;
    if (ksceKernelLockMutex(mutex, 1, 0) < 0)
        return 0;
    frames += count > 0 && count < 60 ? count : 1;
    if (cfg.values[VDC_ENABLE]) {
        /* Recheck only on a change or every 15 vblanks; no per-pixel work. */
        if (changed || frames >= 15) {
            int status = vdc_hw_apply(&matrix);
            if (status == VDC_APPLIED && apply_invert(cfg.values[VDC_INVERT]) < 0)
                status = VDC_HW_ERROR;
            cfg.values[VDC_STATUS] = status;
            changed = 0;
            frames = 0;
            if (status == VDC_UNSUPPORTED || status == VDC_HW_ERROR) {
                cfg.values[VDC_ENABLE] = 0;
                dirty = 1;
            }
        }
    } else if (owned()) {
        int status = vdc_hw_restore();
        if (status == VDC_DISABLED && apply_invert(0) < 0)
            status = VDC_HW_ERROR;
        if (status == VDC_HW_ERROR || cfg.values[VDC_STATUS] == VDC_PENDING)
            cfg.values[VDC_STATUS] = status;
    } else if (cfg.values[VDC_STATUS] == VDC_PENDING)
        cfg.values[VDC_STATUS] = VDC_DISABLED;
    ksceKernelUnlockMutex(mutex, 1);
    return 0;
}

static int worker(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    SceUID cb = ksceKernelCreateCallback("VdcVblank", 0, vblank, 0);
    if (cb < 0) {
        if (ksceKernelLockMutex(mutex, 1, 0) >= 0) {
            worker_failed = 1;
            cfg.values[VDC_ENABLE] = 0;
            cfg.values[VDC_STATUS] = VDC_HW_ERROR;
            ksceKernelUnlockMutex(mutex, 1);
        }
        return cb;
    }
    while (!stop_worker) {
        if (ksceKernelLockMutex(mutex, 1, 0) >= 0) {
            if (dirty) {
                int need = cfg.values[VDC_ENABLE] || owned();
                if (need && !registered) {
                    int r = ksceDisplayRegisterVblankStartCallbackInternal(0, cb);
                    if (r < 0) {
                        cfg.values[VDC_ENABLE] = 0;
                        cfg.values[VDC_STATUS] = VDC_HW_ERROR;
                    } else {
                        registered = 1;
                        frames = 15;
                        changed = 1;
                    }
                }
                dirty = 0;
            }
            if (registered && !cfg.values[VDC_ENABLE] && !owned()) {
                if (ksceDisplayUnregisterVblankStartCallbackInternal(0, cb) >= 0)
                    registered = 0;
                vdc_hw_close();
            }
            ksceKernelUnlockMutex(mutex, 1);
        }
        if (registered)
            ksceKernelDelayThreadCB(100000);
        else
            ksceKernelDelayThread(100000);
    }
    if (registered)
        ksceDisplayUnregisterVblankStartCallbackInternal(0, cb);
    registered = 0;
    ksceKernelDeleteCallback(cb);
    return 0;
}

int module_start(SceSize argc, const void *args);
int _start(SceSize argc, const void *args) __attribute__((weak, alias("module_start")));

int module_start(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    load();
    mutex = ksceKernelCreateMutex("VdcLock", 0, 0, 0);
    if (mutex < 0)
        return SCE_KERNEL_START_FAILED;
    thread = ksceKernelCreateThread("VdcWorker", worker, 0x10000100, 0x4000, 0, 0, 0);
    if (thread < 0 || ksceKernelStartThread(thread, 0, 0) < 0) {
        if (thread >= 0)
            ksceKernelDeleteThread(thread);
        ksceKernelDeleteMutex(mutex);
        return SCE_KERNEL_START_FAILED;
    }
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    if (ksceKernelLockMutex(mutex, 1, 0) < 0)
        return SCE_KERNEL_STOP_FAIL;
    shutting_down = 1;
    cfg.values[VDC_ENABLE] = 0;
    dirty = 1;
    changed = 1;
    ksceKernelUnlockMutex(mutex, 1);
    int outstanding = 1;
    for (int i = 0; i < 20; i++) {
        if (ksceKernelLockMutex(mutex, 1, 0) >= 0) {
            outstanding = owned() || registered;
            ksceKernelUnlockMutex(mutex, 1);
        }
        if (!outstanding)
            break;
        ksceKernelDelayThread(100000);
    }
    /* Do not unload code with outstanding hardware state. Reboot is safe. */
    if (outstanding) {
        if (ksceKernelLockMutex(mutex, 1, 0) >= 0) {
            shutting_down = 0;
            ksceKernelUnlockMutex(mutex, 1);
        }
        return SCE_KERNEL_STOP_FAIL;
    }
    stop_worker = 1;
    SceUInt timeout = 2000000;
    if (ksceKernelWaitThreadEnd(thread, 0, &timeout) < 0)
        return SCE_KERNEL_STOP_FAIL;
    ksceKernelDeleteThread(thread);
    vdc_hw_close();
    ksceKernelDeleteMutex(mutex);
    return SCE_KERNEL_STOP_SUCCESS;
}
