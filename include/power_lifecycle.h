#ifndef VDC_POWER_LIFECYCLE_H
#define VDC_POWER_LIFECYCLE_H
#include <stdint.h>

/* Packed phase + generation. A fresh event invalidates every earlier
 * readiness sample, including suspend immediately followed by resume. */
enum VdcPowerPhase {
    VDC_POWER_UNAVAILABLE,
    VDC_POWER_BLOCKED,
    VDC_POWER_SETTLING,
    VDC_POWER_ACTIVE
};

#define VDC_POWER_PHASE(w) ((unsigned)(w) & 3u)
#define VDC_POWER_GENERATION(w) ((unsigned)(w) >> 2)
#define VDC_POWER_SAMPLES 8u
#define VDC_POWER_POLL_TICKS 5u
#define VDC_POWER_STATUS_KEY 168
#define VDC_POWER_GENERATION_KEY 169
#define VDC_POWER_RESUMES_KEY 170

typedef struct {
    uint32_t word;
    unsigned depth;
    int last_resume, failed;
} VdcPowerLifecycle;

typedef struct {
    uint32_t word, vcount;
    unsigned samples, interval;
} VdcPowerSettle;

void vdc_power_event_begin(VdcPowerLifecycle *s, int resume);
void vdc_power_event_end(VdcPowerLifecycle *s, int result);
int vdc_power_settle_sample(VdcPowerSettle *s, uint32_t word, int head, int vcount);
int vdc_power_sample_due(VdcPowerSettle *s, uint32_t word);
int vdc_power_needs_restore(uint32_t before, uint32_t after, int enabled, unsigned owned);

#ifdef VDC_SUITE
int vdc_power_install(void);
uint32_t vdc_power_snapshot(void);
int vdc_power_active(void);
/* Only pure MMIO transactions may hold this gate. No driver calls, sleeping,
 * storage or allocation while the short interrupt-safe spinlock is held. */
int vdc_power_mmio_enter(uint32_t expected, int *intr);
void vdc_power_mmio_leave(int intr);
int vdc_power_poll(VdcPowerSettle *settle);
int vdc_power_installed(void);
#endif
#endif
