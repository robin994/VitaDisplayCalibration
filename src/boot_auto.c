#include "boot_auto.h"

static int same_record(const VdcSuiteRecord *a, const VdcSuiteRecord *b) {
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    for (unsigned i = 0; i < sizeof(*a); i++)
        if (x[i] != y[i])
            return 0;
    return 1;
}

int vdc_auto_request(const VdcSuiteRecord *saved, VdcConfig *request) {
    if (!saved || !vdc_suite_record_valid(saved))
        return VDC_AUTO_ERROR;
    if (saved->cfg.values[VDC_PROFILE] == VDC_ORIGINAL)
        return VDC_AUTO_OFF;
    *request = saved->cfg;
    request->values[VDC_ENABLE] = 1;
    request->values[VDC_STATUS] = VDC_PENDING;
    return VDC_AUTO_APPLY;
}

int vdc_auto_begin(const VdcAutoIo *io, const VdcSuiteRecord *saved, int *detail) {
    VdcSuiteRecord verify;
    VdcConfig request;
    int state = vdc_auto_request(saved, &request);
    *detail = 0;
    if (state != VDC_AUTO_APPLY)
        return state;
    int rc = io->read(VDC_AUTO_GUARD, &verify);
    /* Even a truncated or unreadable marker blocks automatic activation. */
    if (rc != VDC_READ_MISSING) {
        *detail = rc;
        return VDC_AUTO_BLOCKED;
    }
    rc = io->create(VDC_AUTO_GUARD, saved);
    if (rc < 0) {
        *detail = rc;
        return VDC_AUTO_ERROR;
    }
    rc = io->read(VDC_AUTO_GUARD, &verify);
    if (rc || !same_record(saved, &verify)) {
        *detail = rc ? rc : VDC_READ_INVALID;
        return VDC_AUTO_BLOCKED;
    }
    return VDC_AUTO_APPLY;
}

int vdc_auto_finish(const VdcAutoIo *io, const VdcSuiteRecord *saved) {
    VdcSuiteRecord verify;
    int rc = io->read(VDC_AUTO_GUARD, &verify);
    if (rc || !same_record(saved, &verify))
        return rc ? rc : VDC_READ_INVALID;
    rc = io->remove(VDC_AUTO_GUARD);
    if (rc < 0)
        return rc;
    rc = io->read(VDC_AUTO_GUARD, &verify);
    return rc == VDC_READ_MISSING ? 0 : rc ? rc : VDC_READ_INVALID;
}
