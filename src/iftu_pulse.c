#include "iftu_probe.h"
#include "iftu_pulse.h"
static const uint32_t identity[VDC_CSC_REGS] = {0, 0, 512, 0,    0, 0,    512, 0,
                                                0, 0, 512, 1023, 0, 1023, 0};

int vdc_pulse_identity(const uint32_t state[VDC_CSC_REGS]) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (state[i] != identity[i])
            return 0;
    return 1;
}

void vdc_pulse_gray(uint32_t state[VDC_CSC_REGS]) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        state[i] = identity[i];
    /* BT.709 luma, S3.9 quantization. Every row sums to unity. */
    for (unsigned r = 0; r < 3; r++) {
        state[2 + 3 * r] = 109;
        state[3 + 3 * r] = 366;
        state[4 + 3 * r] = 37;
    }
}

int vdc_pulse_can_restore(const uint32_t current[VDC_CSC_REGS], const uint32_t target[VDC_CSC_REGS],
                          const uint32_t original[VDC_CSC_REGS]) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (current[i] != target[i] && current[i] != original[i])
            return 0;
    return 1;
}
#ifndef VDC_HOST_TEST
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/display.h>

static int same(const uint32_t *a, const uint32_t *b) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static void read_state(const volatile uint32_t *regs, unsigned p, uint32_t *out) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        out[i] = regs[(p * 0x1000u + 0x130) / 4 + i];
}

static int active(const volatile uint32_t *regs) {
    return ksceDisplayGetPrimaryHead() == 0 && (regs[0x2000 / 4] & 1u);
}

static void write_coefficients(volatile uint32_t *regs, unsigned p, const uint32_t *target) {
    unsigned off = (p * 0x1000u + 0x130) / 4;
    /* Never write offsets, clamp limits, CSC enable, other planes or buses. */
    for (unsigned i = 2; i <= 10; i++)
        if (regs[off + i] != target[i])
            regs[off + i] = target[i];
    __asm__ volatile("dsb sy" ::: "memory");
}

/* Same scalar report as test4: stage, result, head, bus, CSC enables,
 * final 15-register snapshots A/B, restore/verification bitmask. */
int vdc_iftu_probe(uint32_t out[VDC_PROBE_WORDS]) {
    for (unsigned i = 0; i < VDC_PROBE_WORDS; i++)
        out[i] = 0xffffffffu;
    out[0] = 1;
    out[36] = 0;
    int head = ksceDisplayGetPrimaryHead();
    out[2] = (uint32_t)head;
    if (head != 0) {
        out[1] = (uint32_t)-1;
        return -1;
    }
    SceKernelAllocMemBlockKernelOpt opt = {0};
    opt.size = sizeof(opt);
    opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PADDR;
    opt.paddr = 0xE5020000u;
    out[0] = 2;
    SceUID block = ksceKernelAllocMemBlock("VdcIftuPulse", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_IO_RW,
                                           0x3000, &opt);
    if (block < 0) {
        out[1] = (uint32_t)block;
        return -1;
    }
    void *base = 0;
    int rc = ksceKernelGetMemBlockBase(block, &base);
    if (rc < 0 || !base) {
        out[1] = (uint32_t)(rc < 0 ? rc : -1);
        ksceKernelFreeMemBlock(block);
        return -1;
    }
    volatile uint32_t *regs = (volatile uint32_t *)base;
    uint32_t original[2][VDC_CSC_REGS], target[VDC_CSC_REGS], current[VDC_CSC_REGS];
    unsigned attempted = 0, applied = 0, restored = 0;
    vdc_pulse_gray(target);
    out[0] = 3;
    rc = ksceDisplayWaitVblankStartInternal(0);
    if (rc < 0 || !active(regs)) {
        rc = -1;
        goto done;
    }
    out[3] = regs[0x2000 / 4];
    for (unsigned p = 0; p < 2; p++) {
        out[4 + p] = regs[(p * 0x1000u + 0x100) / 4];
        read_state(regs, p, original[p]);
        for (unsigned i = 0; i < VDC_CSC_REGS; i++)
            out[6 + p * VDC_CSC_REGS + i] = original[p][i];
    }
    /* Refuse any native state other than the exact one verified in test4. */
    if (out[4] != 1u || out[5] != 1u || !vdc_pulse_identity(original[0]) ||
        !vdc_pulse_identity(original[1])) {
        rc = -2;
        goto done;
    }
    out[0] = 4;
    for (unsigned p = 0; p < 2; p++) {
        if (!active(regs) || regs[(p * 0x1000u + 0x100) / 4] != 1u)
            break;
        read_state(regs, p, current);
        if (!same(current, original[p]))
            break;
        attempted |= 1u << p;
        write_coefficients(regs, p, target);
        read_state(regs, p, current);
        if (!same(current, target))
            break;
        applied |= 1u << p;
    }
    out[0] = 5;
    if (applied == 3u)
        ksceKernelDelayThread(5000000);
    /* A foreign change is never overwritten. Only our known coefficients
     * (including a partial write) may be restored to the captured baseline. */
    if (attempted) {
        out[0] = 6;
        /* Wait for the active screen again; after a suspend this may wait
         * until the next real vblank. Do not perform writes to a sleeping bus. */
        rc = ksceDisplayWaitVblankStartInternal(0);
        if (rc < 0 || !active(regs)) {
            rc = -3;
            goto done;
        }
        for (unsigned p = 0; p < 2; p++) {
            if (!(attempted & (1u << p)))
                continue;
            if (regs[(p * 0x1000u + 0x100) / 4] != 1u)
                continue;
            read_state(regs, p, current);
            if (vdc_pulse_can_restore(current, target, original[p]))
                write_coefficients(regs, p, original[p]);
            read_state(regs, p, current);
            for (unsigned i = 0; i < VDC_CSC_REGS; i++)
                out[6 + p * VDC_CSC_REGS + i] = current[i];
            if (same(current, original[p]))
                restored |= 1u << p;
        }
    }
    out[0] = 7;
    rc = (applied == 3u && restored == 3u) ? 0 : -4;
done:
    out[36] = attempted | (applied << 8) | (restored << 16);
    {
        int free_rc = ksceKernelFreeMemBlock(block);
        if (rc == 0 && free_rc < 0)
            rc = free_rc;
    }
    out[1] = (uint32_t)rc;
    return rc < 0 ? -1 : 0;
}
#endif
