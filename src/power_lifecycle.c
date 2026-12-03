#include "power_lifecycle.h"

void vdc_power_event_begin(VdcPowerLifecycle *s, int resume) {
    if (!s->depth)
        s->failed = 0;
    else if (s->last_resume != (resume != 0))
        s->failed = 1; /* Conflicting nested directions fail closed. */
    s->depth++;
    s->last_resume = resume != 0;
    s->word = ((s->word + 4u) & ~3u) | VDC_POWER_BLOCKED;
}

void vdc_power_event_end(VdcPowerLifecycle *s, int result) {
    if (!s->depth)
        return;
    if (result < 0)
        s->failed = 1;
    if (--s->depth == 0 && s->last_resume && !s->failed)
        s->word = (s->word & ~3u) | VDC_POWER_SETTLING;
}

static void reset_settle(VdcPowerSettle *s, uint32_t word) {
    s->word = word;
    s->vcount = s->samples = s->interval = 0;
}

int vdc_power_sample_due(VdcPowerSettle *s, uint32_t word) {
    if (s->word != word || VDC_POWER_PHASE(word) != VDC_POWER_SETTLING)
        reset_settle(s, word);
    if (VDC_POWER_PHASE(word) != VDC_POWER_SETTLING)
        return 0;
    if (++s->interval < VDC_POWER_POLL_TICKS)
        return 0;
    s->interval = 0;
    return 1;
}

int vdc_power_settle_sample(VdcPowerSettle *s, uint32_t word, int head, int vcount) {
    if (s->word != word)
        reset_settle(s, word);
    if (VDC_POWER_PHASE(word) != VDC_POWER_SETTLING || head != 0 || vcount < 0 ||
        (s->samples && (uint32_t)vcount == s->vcount)) {
        reset_settle(s, word);
        return 0;
    }
    s->vcount = (uint32_t)vcount;
    if (s->samples < VDC_POWER_SAMPLES)
        s->samples++;
    return s->samples == VDC_POWER_SAMPLES;
}

int vdc_power_needs_restore(uint32_t before, uint32_t after, int enabled, unsigned owned) {
    return VDC_POWER_PHASE(after) == VDC_POWER_ACTIVE &&
           VDC_POWER_GENERATION(before) != VDC_POWER_GENERATION(after) && (enabled || owned);
}
