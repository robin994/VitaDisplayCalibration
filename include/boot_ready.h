#ifndef VDC_BOOT_READY_H
#define VDC_BOOT_READY_H
#include <stdint.h>

enum VdcReadyStatus {
    VDC_READY_WAIT,
    VDC_READY_NO_EXPORT,
    VDC_READY_NO_SHELL,
    VDC_READY_NO_PRIMARY,
    VDC_READY_NO_VBLANK,
    VDC_READY_STABILIZING,
    VDC_READY_OK
};

typedef struct {
    int status, pid;
    uint32_t vcount, samples;
} VdcBootReady;

/* Call at least 250 ms apart, only after the minimum startup delay.
 * Require the same registered shell PID, handheld primary head and 32
 * consecutive advancing vblank samples. No framebuffer-owner assumption. */
#define VDC_READY_SAMPLES 32u
/* The existing worker sleeps at least 50 ms per iteration. Start observing
 * the shell after five seconds, but do not read or apply a saved profile
 * until the full display-stability window has completed. */
#define VDC_READY_MIN_TICKS 100u
#define VDC_READY_POLL_TICKS 5u
int vdc_ready_poll_due(unsigned age_ticks, unsigned *interval, int eligible);
int vdc_ready_sample(VdcBootReady *ready, int shell, int head, int vcount);
void vdc_ready_reset(VdcBootReady *ready, int status);
#endif
