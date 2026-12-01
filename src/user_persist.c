/* User-mode persistence. No filesystem operation in a kernel syscall.
 * Keep the device-tested test 2 kernel as the scalar RAM backend. */
#include <psp2/io/fcntl.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include "vdc.h"
#include "diagnostic_record.h"
#include "user_persist.h"
static const char *const paths[] = {"ux0:data/vdc-test3-a.cfg", "ux0:data/vdc-test3-b.cfg"};
static SceUID mutex = -1;
static int loaded, slot = -1, status;
static uint32_t sequence;

static void log_result(const char *event, int rc) {
    char msg[128];
    int n = sceClibSnprintf(msg, sizeof(msg), "VDC persist %s 0x%08x\n", event, (unsigned)rc);
    if (n <= 0 || n >= (int)sizeof(msg))
        return;
    SceUID fd =
        sceIoOpen("ux0:data/vdc-diagnostic.log", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd >= 0) {
        sceIoWrite(fd, msg, n);
        sceIoClose(fd);
    }
}

static int read_record(int i, VdcTestRecord *r) {
    SceUID fd = sceIoOpen(paths[i], SCE_O_RDONLY, 0);
    if (fd < 0)
        return fd;
    int n = sceIoRead(fd, r, sizeof(*r));
    unsigned char extra;
    int tail = sceIoRead(fd, &extra, 1), rc = sceIoClose(fd);
    if (n < 0)
        return n;
    if (tail < 0)
        return tail;
    if (rc < 0)
        return rc;
    return n == (int)sizeof(*r) && tail == 0 && vdc_test_record_valid(r) ? 0 : -1;
}

static int snapshot(VdcConfig *cfg) {
    for (int k = 0; k < VDC_KEY_COUNT; k++) {
        int r = vdcGet(k);
        if (r < 0)
            return r;
        cfg->values[k] = r - VDC_VALUE_BIAS;
    }
    return vdc_config_valid(cfg) ? 0 : -1;
}
#ifdef VDC_IFTU_LIVE
static int same_saved(const VdcConfig *live, const VdcConfig *saved) {
    for (int k = 0; k < VDC_KEY_COUNT; k++) {
        if (k == VDC_ENABLE || k == VDC_STATUS || k == VDC_INVERT)
            continue;
        if (live->values[k] != saved->values[k])
            return 0;
    }
    return 1;
}
#endif
static int persist(void) {
    VdcConfig cfg;
    int rc = snapshot(&cfg);
    if (rc < 0) {
        log_result("snapshot", rc);
        return rc;
    }
    VdcTestRecord r, verify;
    vdc_test_record_make(&r, sequence + 1, &cfg);
    int target = slot == 0 ? 1 : 0;
    SceUID fd = sceIoOpen(paths[target], SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) {
        log_result("open", fd);
        return fd;
    }
    int n = sceIoWrite(fd, &r, sizeof(r));
    int sync = n == (int)sizeof(r) ? sceIoSyncByFd(fd, 0) : -1;
    int close_rc = sceIoClose(fd);
    if (n != (int)sizeof(r)) {
        log_result("write", n);
        return -1;
    }
    if (sync < 0) {
        log_result("sync", sync);
        return sync;
    }
    if (close_rc < 0) {
        log_result("close", close_rc);
        return close_rc;
    }
    rc = read_record(target, &verify);
    if (rc < 0 || verify.sequence != r.sequence || verify.checksum != r.checksum) {
        log_result("verify", rc < 0 ? rc : -1);
        return -1;
    }
    slot = target;
    sequence = r.sequence;
    log_result("saved", (int)sequence);
    return 0;
}

int vdc_user_init(void) {
    mutex = sceKernelCreateMutex("VdcUserSave", 0, 0, 0);
    return mutex < 0 ? mutex : 0;
}

void vdc_user_fini(void) {
    if (mutex >= 0)
        sceKernelDeleteMutex(mutex);
    mutex = -1;
}

int vdc_user_restore(void) {
    if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
        return -1;
    int rc = 0;
    if (!loaded) {
        VdcTestRecord a, b;
        int ar = read_record(0, &a), br = read_record(1, &b);
        log_result("read_a", ar);
        log_result("read_b", br);
        int va = ar == 0, vb = br == 0;
        if (va || vb) {
            slot = vb && (!va || vdc_test_newer(b.sequence, a.sequence)) ? 1 : 0;
            const VdcTestRecord *r = slot ? &b : &a;
            sequence = r->sequence;
#ifdef VDC_IFTU_LIVE
            VdcConfig before;
            rc = snapshot(&before);
            if (rc >= 0 && (same_saved(&before, &r->cfg) || before.values[VDC_ENABLE] ||
                            before.values[VDC_STATUS] == VDC_PENDING)) {
                /* Reopening Settings must not replay old profiles while a
                 * calibration is active, or silently change its display. */
                status = same_saved(&before, &r->cfg) ? 2 : 3;
                loaded = 1;
                log_result("retained_live", status);
                sceKernelUnlockMutex(mutex, 1);
                return 0;
            }
            if (rc < 0) {
                sceKernelUnlockMutex(mutex, 1);
                return rc;
            }
#endif
            /* Apply preset first, then only differences (preserves preset ID). */
            rc = vdcSet(VDC_PROFILE, r->cfg.values[VDC_PROFILE]);
            for (int k = 0; rc >= 0 && k < VDC_KEY_COUNT; k++) {
                if (k == VDC_ENABLE || k == VDC_STATUS || k == VDC_INVERT || k == VDC_PROFILE)
                    continue;
                int current = vdcGet(k);
                if (current < 0) {
                    rc = current;
                    break;
                }
                if (current != VDC_VALUE_BIAS + r->cfg.values[k])
                    rc = vdcSet(k, r->cfg.values[k]);
            }
            VdcConfig current;
            if (rc >= 0)
                rc = snapshot(&current);
#ifdef VDC_IFTU_LIVE
            if (rc >= 0 && !same_saved(&current, &r->cfg))
                rc = -1;
#else
            if (rc >= 0)
                for (int k = 0; k < VDC_KEY_COUNT; k++)
                    if (current.values[k] != r->cfg.values[k]) {
                        rc = -1;
                        break;
                    }
#endif
            status = rc < 0 ? 3 : 2;
            log_result("restored", rc);
        }
        if (rc >= 0)
            loaded = 1;
    }
    sceKernelUnlockMutex(mutex, 1);
    return rc;
}

int vdc_user_get(int key) {
    if (key != VDC_DIAG_SAVE_KEY)
        return vdcGet(key);
    if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
        return -1;
    int r = VDC_VALUE_BIAS + status;
    sceKernelUnlockMutex(mutex, 1);
    return r;
}

int vdc_user_set(int key, int value) {
    if (mutex < 0 || sceKernelLockMutex(mutex, 1, 0) < 0)
        return -1;
    int rc = 0, save = 0;
    if (!loaded)
        rc = -1;
    else if (key == VDC_DIAG_SAVE_KEY) {
        if (value == 1)
            save = 1;
        else if (value < 0 || value > 3)
            rc = -1;
    }
#ifdef VDC_IFTU_LIVE
    else if (key == VDC_ENABLE) {
        if (value >= 0 && value <= 3)
            rc = vdcSet(key, value == 1 || value == 3);
        else
            rc = -1;
    } else if (key == VDC_STATUS)
        rc = vdc_validate_value(key, value) ? 0 : -1;
#endif
    else if (key == VDC_ENABLE || key == VDC_STATUS || key == VDC_INVERT ||
             !vdc_validate_value(key, value))
        rc = -1;
    else {
        rc = vdcSet(key, value);
        save = rc >= 0;
    }
    if (save) {
        int saved = persist();
        status = saved < 0 ? 3 : 2;
    }
    /* A storage failure is visible in the status/log, not a Settings crash. */
    sceKernelUnlockMutex(mutex, 1);
    return rc;
}
