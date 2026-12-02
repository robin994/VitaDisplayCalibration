#include <assert.h>
#include <stdio.h>
#include "boot_ready.h"

int main(void) {
    VdcBootReady r = {0};
    unsigned interval = 0, polls = 0, first = 0, ready_at = 0;
    for (unsigned tick = 0; tick < 600; tick++) {
        if (vdc_ready_poll_due(tick, &interval, 1)) {
            if (!polls++)
                first = tick;
            if (vdc_ready_sample(&r, 12, 0, (int)tick)) {
                ready_at = tick;
                break;
            }
        }
    }
    assert(first == VDC_READY_MIN_TICKS + VDC_READY_POLL_TICKS - 1);
    assert(polls == VDC_READY_SAMPLES);
    assert(ready_at == first + (VDC_READY_SAMPLES - 1) * VDC_READY_POLL_TICKS);
    assert(ready_at < 300); /* Under 15 s in the nominal 50 ms worker. */
    assert(!vdc_ready_poll_due(ready_at + 1, &interval, 0) && !interval);
    for (unsigned i = 1; i < VDC_READY_POLL_TICKS; i++)
        assert(!vdc_ready_poll_due(ready_at + i, &interval, 1));
    assert(vdc_ready_poll_due(ready_at + VDC_READY_POLL_TICKS, &interval, 1));
    vdc_ready_reset(&r, VDC_READY_WAIT);
    assert(!vdc_ready_sample(&r, -1, 0, 0));
    assert(r.status == VDC_READY_NO_SHELL);
    assert(!vdc_ready_sample(&r, 12, 1, 2));
    assert(r.status == VDC_READY_NO_PRIMARY);
    for (unsigned i = 0; i < VDC_READY_SAMPLES - 1; i++)
        assert(!vdc_ready_sample(&r, 12, 0, i + 5));
    assert(r.samples == VDC_READY_SAMPLES - 1 && r.status == VDC_READY_STABILIZING);
    assert(vdc_ready_sample(&r, 12, 0, VDC_READY_SAMPLES + 4));
    assert(r.status == VDC_READY_OK);
    assert(!vdc_ready_sample(&r, 12, 0, VDC_READY_SAMPLES + 4));
    assert(r.status == VDC_READY_NO_VBLANK && !r.samples);
    for (unsigned i = 0; i < VDC_READY_SAMPLES - 1; i++)
        assert(!vdc_ready_sample(&r, 12, 0, i + 100));
    assert(!vdc_ready_sample(&r, 13, 0, 200));
    assert(r.samples == 1 && r.pid == 13);
    assert(!vdc_ready_sample(&r, 13, 1, 201));
    assert(r.status == VDC_READY_NO_PRIMARY && !r.samples);
    assert(!vdc_ready_sample(&r, 13, 0, -1));
    assert(r.status == VDC_READY_NO_VBLANK && !r.samples);
    vdc_ready_reset(&r, VDC_READY_NO_EXPORT);
    assert(r.status == VDC_READY_NO_EXPORT && !r.samples);
    puts(
        "PASS: registered shell, stable handheld head, 32 advancing vblank samples, reset on sleep/head/PID change; no framebuffer owner dependency");
    return 0;
}
