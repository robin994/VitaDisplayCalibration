#include "boot_trial.h"

const char *vdc_trial_phase_path(int phase) {
    static const char *const paths[VDC_PHASE_COUNT] = {
        "ux0:data/vdc-auto-v4.trace-armed",
        "ux0:data/vdc-auto-v4.trace-rename-error",
        "ux0:data/vdc-auto-v4.trace-renamed",
        "ux0:data/vdc-auto-v4.trace-sync-error",
        "ux0:data/vdc-auto-v4.trace-synced",
        "ux0:data/vdc-auto-v4.trace-verify-error",
        "ux0:data/vdc-auto-v4.trace-validated",
        "ux0:data/vdc-auto-v4.trace-skipped",
        "ux0:data/vdc-auto-v4.trace-applying",
        "ux0:data/vdc-auto-v4.trace-applied",
        "ux0:data/vdc-auto-v4.trace-hw-foreign",
        "ux0:data/vdc-auto-v4.trace-hw-io",
        "ux0:data/vdc-auto-v4.trace-hw-restore",
        "ux0:data/vdc-auto-v4.trace-hw-deferred",
        "ux0:data/vdc-auto-v4.trace-invalid",
    };
    return phase >= 0 && phase < VDC_PHASE_COUNT ? paths[phase] : 0;
}

static int same_record(const VdcSuiteRecord *a, const VdcSuiteRecord *b) {
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    for (unsigned i = 0; i < sizeof(*a); i++)
        if (x[i] != y[i])
            return 0;
    return 1;
}

int vdc_trial_matches(const VdcSuiteRecord *ticket, const VdcSuiteRecord *saved) {
    if (!vdc_suite_record_valid(ticket) || !vdc_suite_record_valid(saved) ||
        ticket->prefs.auto_boot != 1 || ticket->prefs.brightness || ticket->prefs.night_mode ||
        ticket->cfg.values[VDC_ENABLE] != 1 || saved->prefs.auto_boot ||
        saved->cfg.values[VDC_ENABLE] || ticket->sequence != saved->sequence)
        return 0;
    for (int k = 0; k < VDC_KEY_COUNT; k++)
        if (k != VDC_ENABLE && ticket->cfg.values[k] != saved->cfg.values[k])
            return 0;
    return 1;
}

int vdc_trial_prepare(const VdcTrialIo *io, const VdcSuiteRecord *saved, VdcConfig *request) {
    VdcSuiteRecord ticket, verify;
    /* Any existing pending file is a consumed consent, including a corrupt one. */
    if (io->read(VDC_TRIAL_PENDING, &verify) != VDC_READ_MISSING)
        return VDC_TRIAL_BLOCKED;
    int rc = io->read(VDC_TRIAL_ARMED, &ticket);
    if (rc == VDC_READ_MISSING)
        return VDC_TRIAL_OFF;
    if (rc || !saved || !vdc_trial_matches(&ticket, saved))
        return VDC_TRIAL_ERROR;
    /* Do not expose a request until durable consumption has been verified. */
    if (io->consume() < 0 || io->read(VDC_TRIAL_ARMED, &verify) != VDC_READ_MISSING ||
        io->read(VDC_TRIAL_PENDING, &verify) != 0 || !same_record(&ticket, &verify))
        return VDC_TRIAL_BLOCKED;
    *request = ticket.cfg;
    return VDC_TRIAL_APPLY;
}
