#include <assert.h>
#include <stdio.h>
#include "iftu_pulse.h"

int main(void) {
    uint32_t base[VDC_CSC_REGS] = {0, 0, 512, 0, 0, 0, 512, 0, 0, 0, 512, 1023, 0, 1023, 0};
    uint32_t gray[VDC_CSC_REGS], current[VDC_CSC_REGS];
    assert(vdc_pulse_identity(base));
    vdc_pulse_gray(gray);
    assert(!vdc_pulse_identity(gray));
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (i < 2 || i > 10)
            assert(gray[i] == base[i]);
    for (unsigned r = 0; r < 3; r++)
        assert(gray[2 + 3 * r] + gray[3 + 3 * r] + gray[4 + 3 * r] == 512);
    assert(vdc_pulse_can_restore(gray, gray, base));
    assert(vdc_pulse_can_restore(base, gray, base));
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        current[i] = i % 2 ? gray[i] : base[i];
    assert(vdc_pulse_can_restore(current, gray, base));
    for (unsigned i = 0; i < VDC_CSC_REGS; i++) {
        uint32_t prev = current[i];
        current[i] = 0x10000u;
        assert(!vdc_pulse_can_restore(current, gray, base));
        current[i] = prev;
    }
    puts(
        "PASS: exact identity guard, grayscale row sums, no offset/clamp changes, partial rollback, foreign-change rejection");
    return 0;
}
