#include <psp2/io/fcntl.h>
#include "suite_store.h"
#include "diagnostic_record.h"
#ifdef VDC_QUICK_API
#include "quick_profile.h"
#endif
#ifdef VDC_BOOT_TRIAL
#include "boot_trial.h"
#endif

#define NOT_FOUND ((int)0x80010002u)
static const char *const paths[] = {"ux0:data/vdc-suite-a.cfg", "ux0:data/vdc-suite-b.cfg"};
#ifndef VDC_MANUAL_ONLY
static const char guard[] = "ux0:data/vdc-boot.pending";
#endif

static int read_exact(const char *path, void *data, unsigned size) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0)
        return fd;
    int n = sceIoRead(fd, data, size);
    unsigned char extra;
    int tail = sceIoRead(fd, &extra, 1), rc = sceIoClose(fd);
    return n == (int)size && tail == 0 && rc >= 0 ? 0 : -1;
}

static int write_exact(const char *path, const void *data, unsigned size, int exclusive) {
    SceUID fd =
        sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | (exclusive ? SCE_O_EXCL : SCE_O_TRUNC), 0666);
    if (fd < 0)
        return fd;
    int n = sceIoWrite(fd, data, size);
    int sync = n == (int)size ? sceIoSyncByFd(fd, 0) : -1;
    int close = sceIoClose(fd);
    return n == (int)size && sync >= 0 && close >= 0 ? 0 : -1;
}

int vdc_store_load(VdcSuiteRecord *r, int *slot, int strict) {
    VdcSuiteRecord a, b;
    int ar = read_exact(paths[0], &a, sizeof(a)), br = read_exact(paths[1], &b, sizeof(b));
    int va = ar == 0 && vdc_suite_record_valid(&a), vb = br == 0 && vdc_suite_record_valid(&b);
    /* A corrupt newest record must not resurrect an older auto-boot consent. */
    if (strict && ((!va && ar != NOT_FOUND) || (!vb && br != NOT_FOUND)))
        return -1;
    if (!va && !vb)
        return ar == NOT_FOUND && br == NOT_FOUND ? 1 : -1;
    *slot = vb && (!va || vdc_suite_newer(b.sequence, a.sequence)) ? 1 : 0;
    *r = *slot ? b : a;
    return 0;
}

int vdc_store_save(VdcSuiteRecord *r, int *slot) {
    int next = *slot == 0 ? 1 : 0;
    VdcSuiteRecord verify;
    if (!vdc_suite_record_valid(r) || write_exact(paths[next], r, sizeof(*r), 0) < 0 ||
        read_exact(paths[next], &verify, sizeof(verify)) < 0 || !vdc_suite_record_valid(&verify) ||
        verify.sequence != r->sequence || verify.checksum != r->checksum)
        return -1;
    *slot = next;
    return 0;
}

#ifdef VDC_QUICK_API
int vdc_store_custom_save(const VdcSuiteRecord *r) {
    static const char *const custom[] = {VDC_CUSTOM_A, VDC_CUSTOM_B};
    VdcSuiteRecord old[2], verify;
    int valid[2];
    if (!vdc_suite_record_valid(r) || r->cfg.values[VDC_PROFILE] != VDC_CUSTOM)
        return -1;
    for (int i = 0; i < 2; i++) {
        int rc = read_exact(custom[i], &old[i], sizeof(old[i]));
        valid[i] = rc == 0 && vdc_suite_record_valid(&old[i]) &&
                   old[i].cfg.values[VDC_PROFILE] == VDC_CUSTOM;
        if (!valid[i] && rc != NOT_FOUND)
            return -1;
    }
    int slot = valid[1] && (!valid[0] || vdc_suite_newer(old[1].sequence, old[0].sequence)) ? 1
               : valid[0]                                                                   ? 0
                                                                                            : -1;
    int next = slot == 0 ? 1 : 0;
    return write_exact(custom[next], r, sizeof(*r), 0) == 0 &&
                   read_exact(custom[next], &verify, sizeof(verify)) == 0 &&
                   vdc_suite_record_valid(&verify) && verify.sequence == r->sequence &&
                   verify.checksum == r->checksum
               ? 0
               : -1;
}
#endif

int vdc_store_migrate(VdcConfig *cfg) {
    VdcTestRecord a, b;
    int va =
        read_exact("ux0:data/vdc-test3-a.cfg", &a, sizeof(a)) == 0 && vdc_test_record_valid(&a);
    int vb =
        read_exact("ux0:data/vdc-test3-b.cfg", &b, sizeof(b)) == 0 && vdc_test_record_valid(&b);
    if (!va && !vb)
        return -1;
    *cfg = (vb && (!va || vdc_test_newer(b.sequence, a.sequence))) ? b.cfg : a.cfg;
    return 0;
}

#ifdef VDC_BOOT_TRIAL
static int remove_ticket(const char *path) {
    int rc = sceIoRemove(path);
    if (rc < 0 && rc != NOT_FOUND)
        return rc;
    VdcSuiteRecord verify;
    return read_exact(path, &verify, sizeof(verify)) == NOT_FOUND ? 0 : -1;
}

int vdc_trial_store_armed(void) {
    VdcSuiteRecord ticket, pending;
    if (read_exact(VDC_TRIAL_PENDING, &pending, sizeof(pending)) != NOT_FOUND)
        return 0;
    int rc = read_exact(VDC_TRIAL_ARMED, &ticket, sizeof(ticket));
    if (rc == NOT_FOUND)
        return 0;
    return rc == 0 && vdc_suite_record_valid(&ticket) && ticket.prefs.auto_boot == 1 &&
                   ticket.cfg.values[VDC_ENABLE] == 1 && !ticket.prefs.brightness &&
                   !ticket.prefs.night_mode
               ? 1
               : -1;
}

int vdc_trial_store_disarm(void) {
    int rc = remove_ticket(VDC_TRIAL_ARMED);
    return rc < 0 ? rc : sceIoSync("ux0:", 0);
}

int vdc_trial_store_arm(const VdcConfig *cfg, uint32_t sequence) {
    if (!vdc_config_valid(cfg) || cfg->values[VDC_ENABLE] != 1 ||
        cfg->values[VDC_STATUS] != VDC_APPLIED)
        return -1;
    VdcSuitePrefs p;
    VdcSuiteRecord ticket, verify;
    vdc_suite_defaults(&p);
    p.auto_boot = 1;
    vdc_suite_record_make(&ticket, sequence, cfg, &p);
    /* Only explicit, renewed consent after a successful manual test may
     * replace a consumed ticket. Clear any old armed ticket first. */
    if (vdc_trial_store_disarm() < 0 || remove_ticket(VDC_TRIAL_PENDING) < 0)
        return -1;
    for (int i = 0; i < VDC_PHASE_COUNT; i++)
        if (remove_ticket(vdc_trial_phase_path(i)) < 0)
            return -1;
    /* Pre-create the diagnostic copy from user mode. No new kernel write
     * import is needed. A trace failure must not arm a trial. */
    const char *trace = vdc_trial_phase_path(VDC_PHASE_ARMED);
    if (sceIoSync("ux0:", 0) < 0 || write_exact(trace, &ticket, sizeof(ticket), 1) < 0 ||
        read_exact(trace, &verify, sizeof(verify)) < 0 || !vdc_suite_record_valid(&verify) ||
        verify.checksum != ticket.checksum || verify.sequence != sequence ||
        write_exact(VDC_TRIAL_ARMED, &ticket, sizeof(ticket), 1) < 0 || sceIoSync("ux0:", 0) < 0 ||
        read_exact(VDC_TRIAL_ARMED, &verify, sizeof(verify)) < 0 ||
        !vdc_suite_record_valid(&verify) || verify.checksum != ticket.checksum ||
        verify.sequence != sequence) {
        (void)vdc_trial_store_disarm();
        return -1;
    }
    return 0;
}
#endif

#ifndef VDC_MANUAL_ONLY
int vdc_guard_present(void) {
    SceUID fd = sceIoOpen(guard, SCE_O_RDONLY, 0);
    if (fd == NOT_FOUND)
        return 0;
    if (fd < 0)
        return -1;
    sceIoClose(fd);
    return 1;
}

int vdc_guard_create(uint32_t token) {
    uint32_t data[2] = {0x47434456u, token}, verify[2];
    if (write_exact(guard, data, sizeof(data), 1) < 0)
        return -1;
    if (sceIoSync("ux0:", 0) < 0)
        return -1;
    if (read_exact(guard, verify, sizeof(verify)) < 0 || verify[0] != data[0] ||
        verify[1] != data[1])
        return -1;
    return 0;
}

int vdc_guard_clear(uint32_t token) {
    uint32_t data[2];
    if (read_exact(guard, data, sizeof(data)) < 0 || data[0] != 0x47434456u || data[1] != token)
        return -1;
    return sceIoRemove(guard);
}

int vdc_guard_reset(void) {
    int exists = vdc_guard_present();
    return exists == 0 ? 0 : exists == 1 ? sceIoRemove(guard) : -1;
}
#endif
