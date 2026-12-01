#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "iftu_live.h"
static const uint32_t identity[VDC_CSC_REGS] = {0, 0, 512, 0,    0, 0,    512, 0,
                                                0, 0, 512, 1023, 0, 1023, 0};

typedef struct {
    uint32_t plane[2][VDC_CSC_REGS];
    unsigned writes;
    int fail_plane, fail_read, fail_count;
} Fake;

static void reset(Fake *f) {
    memset(f, 0, sizeof(*f));
    memcpy(f->plane[0], identity, sizeof(identity));
    memcpy(f->plane[1], identity, sizeof(identity));
    f->fail_plane = -1;
    f->fail_read = -1;
}

static int read_fake(void *ctx, unsigned p, uint32_t *out) {
    Fake *f = ctx;
    if ((int)p == f->fail_read)
        return -1;
    memcpy(out, f->plane[p], sizeof(identity));
    return 0;
}

static int replace_fake(void *ctx, unsigned p, const uint32_t *expected, const uint32_t *target) {
    Fake *f = ctx;
    if (memcmp(f->plane[p], expected, sizeof(identity)))
        return -1;
    assert(vdc_live_target_valid(target));
#ifndef VDC_IFTU_LEVELS
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (i < 2 || i > 10)
            assert(target[i] == expected[i]);
#endif
    f->writes++;
    if ((int)p == f->fail_plane && f->fail_count) {
        f->fail_count--;
        for (unsigned i = 2; i < 6; i++)
            f->plane[p][i] = target[i];
        return -1;
    }
    memcpy(f->plane[p], target, sizeof(identity));
    return 0;
}

int main(void) {
    Fake f;
    reset(&f);
    VdcLiveIo io = {&f, read_fake, replace_fake};
    VdcLiveState s = {0};
    VdcConfig c;
    vdc_defaults(&c);
    uint32_t target[VDC_CSC_REGS], warm[VDC_CSC_REGS];
    vdc_live_target(&c, target);
    assert(!memcmp(target, identity, sizeof(target)));
    assert(vdc_set_value(&c, VDC_SAT, 0) == 0);
    vdc_live_target(&c, target);
    for (unsigned r = 0; r < 3; r++)
        assert(target[2 + r * 3] + target[3 + r * 3] + target[4 + r * 3] >= 511 &&
               target[2 + r * 3] + target[3 + r * 3] + target[4 + r * 3] <= 513);
    assert(vdc_live_transaction(&s, &io, 0, target) == VDC_LIVE_OK && f.writes == 0);
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_OK && s.owned == 3 &&
           f.writes == 2);
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_OK && f.writes == 2);
    vdc_defaults(&c);
    assert(vdc_set_value(&c, VDC_TEMP, 4500) == 0);
    vdc_live_target(&c, warm);
    assert(warm[2] == 512 && warm[6] < 512 && warm[10] < warm[6]);
    assert(vdc_live_transaction(&s, &io, 1, warm) == VDC_LIVE_OK && f.writes == 4);
    assert(!memcmp(f.plane[0], warm, sizeof(warm)) && !memcmp(f.plane[1], warm, sizeof(warm)));
    assert(vdc_live_transaction(&s, &io, 0, target) == VDC_LIVE_OK && !s.owned && f.writes == 6);
    assert(!memcmp(f.plane[0], identity, sizeof(identity)) &&
           !memcmp(f.plane[1], identity, sizeof(identity)));
    /* A foreign matrix on activation means no writes to either plane. */
    reset(&f);
    f.plane[1][2] = 500;
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_FOREIGN && !s.owned && !f.writes);
    /* If Sony changes a plane after apply, leave that plane alone and
     * restore only the plane still owned by us. */
    reset(&f);
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_OK);
    f.plane[1][2] = 500;
    assert(vdc_live_transaction(&s, &io, 1, warm) == VDC_LIVE_FOREIGN && !s.owned);
    assert(f.plane[1][2] == 500 && !memcmp(f.plane[0], identity, sizeof(identity)));
    /* Inject partial writes on the second plane and verify rollback. */
    reset(&f);
    f.fail_plane = 1;
    f.fail_count = 1;
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_IO && !s.owned);
    assert(!memcmp(f.plane[0], identity, sizeof(identity)) &&
           !memcmp(f.plane[1], identity, sizeof(identity)));
    /* Lost bus during restore must retain ownership for a later retry. */
    reset(&f);
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_OK);
    f.fail_read = 1;
    assert(vdc_live_transaction(&s, &io, 0, target) == VDC_LIVE_RESTORE_PENDING && s.owned == 2);
    f.fail_read = -1;
    assert(vdc_live_transaction(&s, &io, 0, target) == VDC_LIVE_OK && !s.owned);
    /* Driver reset to identity is safe to reacquire on explicit reapply. */
    reset(&f);
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_OK);
    memcpy(f.plane[0], identity, sizeof(identity));
    memcpy(f.plane[1], identity, sizeof(identity));
    assert(vdc_live_transaction(&s, &io, 1, warm) == VDC_LIVE_OK && s.owned == 3);
    assert(vdc_live_transaction(&s, &io, 0, warm) == VDC_LIVE_OK && !s.owned);
    /* Stored advanced levels cannot alter the not-yet-tested registers. */
    vdc_defaults(&c);
    assert(vdc_set_value(&c, VDC_BLACK, 20) == 0);
    assert(vdc_set_value(&c, VDC_WHITE, 80) == 0);
    assert(vdc_set_value(&c, VDC_LIFT, 15) == 0);
    vdc_live_target(&c, target);
#ifdef VDC_IFTU_LEVELS
    assert(target[0] == 153 && target[1] == 153 && target[11] == 818 && target[12] == 204 &&
           target[13] == 818 && target[14] == 204);
    assert(vdc_live_target_valid(target));
    assert(target[2] < 512 && target[2] == target[6] && target[6] == target[10]);
    reset(&f);
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_OK && s.owned == 3);
    assert(!memcmp(f.plane[0], target, sizeof(target)) &&
           !memcmp(f.plane[1], target, sizeof(target)));
    assert(vdc_live_transaction(&s, &io, 0, target) == VDC_LIVE_OK && !s.owned);
    assert(!memcmp(f.plane[0], identity, sizeof(identity)) &&
           !memcmp(f.plane[1], identity, sizeof(identity)));
    /* Reject invalid or out-of-range register targets before any writes. */
    reset(&f);
    target[0] = 154;
    assert(!vdc_live_target_valid(target));
    assert(vdc_live_transaction(&s, &io, 1, target) == VDC_LIVE_IO && !f.writes);
    for (int black = 0; black <= 20; black++)
        for (int white = 80; white <= 100; white++)
            for (int lift = 0; lift <= 15; lift++) {
                vdc_set_value(&c, VDC_BLACK, black);
                vdc_set_value(&c, VDC_WHITE, white);
                vdc_set_value(&c, VDC_LIFT, lift);
                vdc_live_target(&c, target);
                assert(vdc_live_target_valid(target));
            }
    puts("PASS: advanced levels all 7056 combinations, bounded register targets, exact restore");
#else
    assert(!memcmp(target, identity, sizeof(identity)));
#endif
    puts(
        "PASS: live identity, grayscale, temperature, repeated updates, two-plane rollback, foreign ownership, restore retry, safe clamp guard");
    return 0;
}
