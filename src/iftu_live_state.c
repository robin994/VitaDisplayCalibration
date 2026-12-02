#include "iftu_live.h"
/* Both planes of the device-tested handheld bus returned exactly this state.
 * Do not assume that another native matrix is ours. */
static const uint32_t identity[VDC_CSC_REGS] = {0, 0, 512, 0,    0, 0,    512, 0,
                                                0, 0, 512, 1023, 0, 1023, 0};

static int equal(const uint32_t *a, const uint32_t *b) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static void copy(uint32_t *d, const uint32_t *s) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        d[i] = s[i];
}

void vdc_live_target_temperature(const VdcConfig *cfg, uint32_t out[VDC_CSC_REGS],
                                 int temperature) {
    VdcMatrix m;
    vdc_matrix_temperature(cfg, &m, temperature);
    copy(out, identity);
#ifdef VDC_IFTU_LEVELS
    vdc_compose_state(&m, identity, out);
#else
    /* Test 6 uses only the nine matrix coefficients proven writable by test 5.
     * The offset/clamp controls are retained in storage, not applied yet. */
    vdc_compose_csc(&m, identity + 2, out + 2);
#endif
}

void vdc_live_target(const VdcConfig *cfg, uint32_t out[VDC_CSC_REGS]) {
    vdc_live_target_temperature(cfg, out, 0);
}

int vdc_live_target_valid(const uint32_t target[VDC_CSC_REGS]) {
    for (unsigned i = 2; i <= 10; i++)
        if (target[i] & ~VDC_CSC_MASK)
            return 0;
#ifdef VDC_IFTU_LEVELS
    /* With the measured identity baseline and the exposed control ranges,
     * lift is at most 153/1023, minima <=204 and maxima >=818. The
     * separation also holds during a partial write or restore. */
    if (target[0] > 153 || target[1] > 153 || target[0] != target[1])
        return 0;
    if (target[11] < 818 || target[11] > 1023 || target[13] != target[11])
        return 0;
    if (target[12] > 204 || target[14] != target[12])
        return 0;
#else
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if ((i < 2 || i > 10) && target[i] != identity[i])
            return 0;
#endif
    return 1;
}

static int ours_or_partial(const VdcLiveState *s, unsigned p, const uint32_t *v) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (v[i] != s->previous[p][i] && v[i] != s->last[p][i])
            return 0;
    return 1;
}

static int restore(VdcLiveState *s, const VdcLiveIo *io) {
    int foreign = 0;
    for (unsigned p = 0; p < 2; p++) {
        unsigned bit = 1u << p;
        if (!(s->owned & bit))
            continue;
        uint32_t current[VDC_CSC_REGS], after[VDC_CSC_REGS];
        if (io->read(io->context, p, current) < 0)
            continue;
        if (equal(current, identity)) {
            s->owned &= ~bit;
            continue;
        }
        if (!ours_or_partial(s, p, current)) {
            s->owned &= ~bit;
            foreign = 1;
            continue;
        }
        /* Preserve the values that a partially completed restore can leave. */
        copy(s->previous[p], current);
        copy(s->last[p], identity);
        (void)io->replace(io->context, p, current, identity);
        if (io->read(io->context, p, after) == 0) {
            if (equal(after, identity))
                s->owned &= ~bit;
            else if (!ours_or_partial(s, p, after)) {
                s->owned &= ~bit;
                foreign = 1;
            }
        }
    }
    return s->owned ? VDC_LIVE_RESTORE_PENDING : foreign ? VDC_LIVE_FOREIGN : VDC_LIVE_OK;
}

int vdc_live_transaction(VdcLiveState *s, const VdcLiveIo *io, int enable,
                         const uint32_t target[VDC_CSC_REGS]) {
    if (!enable)
        return restore(s, io);
    if (!vdc_live_target_valid(target)) {
        int rc = restore(s, io);
        return rc == VDC_LIVE_OK ? VDC_LIVE_IO : rc;
    }
    uint32_t current[2][VDC_CSC_REGS], after[VDC_CSC_REGS];
    int failure = VDC_LIVE_OK;
    for (unsigned p = 0; p < 2; p++) {
        unsigned bit = 1u << p;
        if (io->read(io->context, p, current[p]) < 0) {
            failure = VDC_LIVE_IO;
            break;
        }
        if (equal(current[p], identity))
            s->owned &= ~bit;
        else if (!(s->owned & bit) || !equal(current[p], s->last[p])) {
            failure = VDC_LIVE_FOREIGN;
            break;
        }
    }
    for (unsigned p = 0; p < 2 && failure == VDC_LIVE_OK; p++) {
        unsigned bit = 1u << p;
        if (equal(current[p], target))
            continue;
        copy(s->previous[p], current[p]);
        copy(s->last[p], target);
        s->owned |= bit;
        int rc = io->replace(io->context, p, current[p], target);
        if (rc < 0 || io->read(io->context, p, after) < 0 || !equal(after, target)) {
            failure = VDC_LIVE_IO;
            break;
        }
        if (equal(target, identity))
            s->owned &= ~bit;
    }
    if (failure != VDC_LIVE_OK) {
        int r = restore(s, io);
        if (r == VDC_LIVE_RESTORE_PENDING)
            return r;
        if (r == VDC_LIVE_FOREIGN)
            return r;
    }
    return failure;
}
