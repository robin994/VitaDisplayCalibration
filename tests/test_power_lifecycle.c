#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "power_lifecycle.h"

int main(void) {
    VdcPowerLifecycle p = {VDC_POWER_ACTIVE, 0, 0, 0};
    VdcPowerSettle s = {0};
    uint32_t original = p.word;
    vdc_power_event_begin(&p, 0);
    assert(VDC_POWER_PHASE(p.word) == VDC_POWER_BLOCKED && p.depth == 1);
    vdc_power_event_end(&p, 0);
    assert(VDC_POWER_PHASE(p.word) == VDC_POWER_BLOCKED && !p.depth);
    assert(!vdc_power_sample_due(&s, p.word));
    assert(!vdc_power_needs_restore(original, p.word, 1, 3));
    vdc_power_event_begin(&p, 1);
    vdc_power_event_begin(&p, 1);
    vdc_power_event_end(&p, 0);
    assert(p.depth == 1 && VDC_POWER_PHASE(p.word) == VDC_POWER_BLOCKED);
    vdc_power_event_end(&p, 0);
    assert(!p.depth && VDC_POWER_PHASE(p.word) == VDC_POWER_SETTLING);
    uint32_t waking = p.word;
    for (unsigned i = 0; i < VDC_POWER_POLL_TICKS - 1; i++)
        assert(!vdc_power_sample_due(&s, waking));
    assert(vdc_power_sample_due(&s, waking));
    for (unsigned i = 0; i < VDC_POWER_SAMPLES - 1; i++)
        assert(!vdc_power_settle_sample(&s, waking, 0, 10 + i));
    assert(s.samples == VDC_POWER_SAMPLES - 1);
    assert(!vdc_power_settle_sample(&s, waking, 0, 10 + VDC_POWER_SAMPLES - 2) && !s.samples);
    assert(!vdc_power_settle_sample(&s, waking, 1, 50));
    assert(!vdc_power_settle_sample(&s, waking, 0, -1));
    for (unsigned i = 0; i < VDC_POWER_SAMPLES - 1; i++)
        assert(!vdc_power_settle_sample(&s, waking, 0, 100 + i));
    vdc_power_event_begin(&p, 0);
    vdc_power_event_end(&p, 0);
    vdc_power_event_begin(&p, 1);
    vdc_power_event_end(&p, 0);
    assert(p.word != waking);
    assert(!vdc_power_settle_sample(&s, p.word, 0, 200) && s.samples == 1);
    for (unsigned i = 1; i < VDC_POWER_SAMPLES - 1; i++)
        assert(!vdc_power_settle_sample(&s, p.word, 0, 200 + i));
    assert(vdc_power_settle_sample(&s, p.word, 0, 200 + VDC_POWER_SAMPLES - 1));
    p.word = (p.word & ~3u) | VDC_POWER_ACTIVE;
    assert(vdc_power_needs_restore(original, p.word, 1, 0));
    assert(vdc_power_needs_restore(original, p.word, 0, 1));
    assert(!vdc_power_needs_restore(original, p.word, 0, 0));
    assert(!vdc_power_needs_restore(p.word, p.word, 1, 3));
    vdc_power_event_begin(&p, 1);
    vdc_power_event_end(&p, -7);
    assert(VDC_POWER_PHASE(p.word) == VDC_POWER_BLOCKED);
    vdc_power_event_begin(&p, 0);
    vdc_power_event_begin(&p, 1);
    vdc_power_event_end(&p, 0);
    vdc_power_event_end(&p, 0);
    assert(VDC_POWER_PHASE(p.word) == VDC_POWER_BLOCKED);
    vdc_power_event_begin(&p, 1);
    vdc_power_event_end(&p, 0);
    assert(VDC_POWER_PHASE(p.word) == VDC_POWER_SETTLING);
    puts(
        "PASS: power generations, nested dispatch, blocked failed resume, settling reset on stalled vblank/head/suspend, exactly one restore, disabled untouched");
    return 0;
}
