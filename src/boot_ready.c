#include "boot_ready.h"

int vdc_ready_poll_due(unsigned age_ticks, unsigned *interval, int eligible) {
    if (!eligible || age_ticks < VDC_READY_MIN_TICKS) {
        *interval = 0;
        return 0;
    }
    if (++*interval < VDC_READY_POLL_TICKS)
        return 0;
    *interval = 0;
    return 1;
}

void vdc_ready_reset(VdcBootReady *r, int status) {
    *r = (VdcBootReady){0};
    r->status = status;
}

int vdc_ready_sample(VdcBootReady *r, int shell, int head, int vcount) {
    if (shell <= 0) {
        vdc_ready_reset(r, VDC_READY_NO_SHELL);
        return 0;
    }
    if (head != 0) {
        vdc_ready_reset(r, VDC_READY_NO_PRIMARY);
        return 0;
    }
    if (vcount < 0 || (r->samples && r->pid == shell && (uint32_t)vcount == r->vcount)) {
        vdc_ready_reset(r, VDC_READY_NO_VBLANK);
        return 0;
    }
    if (!r->samples || r->pid != shell) {
        vdc_ready_reset(r, VDC_READY_STABILIZING);
        r->pid = shell;
    }
    r->vcount = (uint32_t)vcount;
    if (r->samples < VDC_READY_SAMPLES)
        r->samples++;
    r->status = r->samples >= VDC_READY_SAMPLES ? VDC_READY_OK : VDC_READY_STABILIZING;
    return r->status == VDC_READY_OK;
}
