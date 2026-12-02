#include "boot_read.h"

void vdc_boot_read(VdcReadRecord read_record, VdcBootReadResult *out) {
    VdcSuiteRecord r[2];
    int valid[2];
    *out = (VdcBootReadResult){VDC_READ_ERROR, 0, 0, {0, 0}};
    for (int i = 0; i < 2; i++) {
        int rc = read_record(i, &r[i]);
        if (rc == 0 && !vdc_suite_record_valid(&r[i]))
            rc = VDC_READ_INVALID;
        out->error[i] = rc;
        valid[i] = rc == 0;
    }
    /* A corrupt or inaccessible slot is not silently treated as missing. */
    if ((!valid[0] && out->error[0] != VDC_READ_MISSING) ||
        (!valid[1] && out->error[1] != VDC_READ_MISSING) || (!valid[0] && !valid[1]))
        return;
    int i = valid[1] && (!valid[0] || vdc_suite_newer(r[1].sequence, r[0].sequence));
    out->slot = i + 1;
    out->sequence = r[i].sequence;
    out->status = VDC_READ_OK;
}

int vdc_boot_read_get(const VdcBootReadResult *r, int key) {
    switch (key) {
    case VDC_BOOT_READ_STATUS:
        return r->status;
    case VDC_BOOT_READ_SLOT:
        return r->slot;
    case VDC_BOOT_READ_SEQUENCE_LO:
        return r->sequence & 0xffffu;
    case VDC_BOOT_READ_SEQUENCE_HI:
        return r->sequence >> 16;
    case VDC_BOOT_READ_A_LO:
        return (uint32_t)r->error[0] & 0xffffu;
    case VDC_BOOT_READ_A_HI:
        return (uint32_t)r->error[0] >> 16;
    case VDC_BOOT_READ_B_LO:
        return (uint32_t)r->error[1] & 0xffffu;
    case VDC_BOOT_READ_B_HI:
        return (uint32_t)r->error[1] >> 16;
    default:
        return -1;
    }
}
