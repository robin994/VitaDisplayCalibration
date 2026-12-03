#include "iftu_live.h"
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/display.h>
#ifdef VDC_SUITE
#include <psp2kern/kernel/threadmgr.h>
#include "power_lifecycle.h"

/* A scheduled update must not wait forever for a sleeping display. */
static int wait_active_vblank(uint32_t epoch) {
    if (vdc_power_snapshot() != epoch || VDC_POWER_PHASE(epoch) != VDC_POWER_ACTIVE)
        return 0;
    int before = ksceDisplayGetVcountInternal(0);
    if (before < 0)
        return 0;
    for (int i = 0; i < 50; i++) {
        ksceKernelDelayThread(1000);
        if (vdc_power_snapshot() != epoch || ksceDisplayGetPrimaryHead() != 0)
            return 0;
        int now = ksceDisplayGetVcountInternal(0);
        if (now < 0)
            return 0;
        if (now != before)
            return vdc_power_snapshot() == epoch;
    }
    return 0;
}
#endif

static int read_plane(void *context, unsigned p, uint32_t out[VDC_CSC_REGS]) {
    const volatile uint32_t *r = (const volatile uint32_t *)context;
    if (p >= 2 ||
#ifndef VDC_SUITE
        ksceDisplayGetPrimaryHead() != 0 ||
#endif
        !(r[0x2000 / 4] & 1u) || r[(p * 0x1000u + 0x100) / 4] != 1u)
        return -1;
    unsigned off = (p * 0x1000u + 0x130) / 4;
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        out[i] = r[off + i];
    return 0;
}

static int replace_plane(void *context, unsigned p, const uint32_t expected[VDC_CSC_REGS],
                         const uint32_t target[VDC_CSC_REGS]) {
    uint32_t current[VDC_CSC_REGS];
    if (read_plane(context, p, current) < 0)
        return -1;
    if (!vdc_live_target_valid(target))
        return -1;
    for (unsigned i = 0; i < VDC_CSC_REGS; i++) {
        if (current[i] != expected[i])
            return -1;
#ifndef VDC_IFTU_LEVELS
        if ((i < 2 || i > 10) && target[i] != expected[i])
            return -1;
#endif
        if (i >= 2 && i <= 10 && (target[i] & ~VDC_CSC_MASK))
            return -1;
    }
    volatile uint32_t *r = (volatile uint32_t *)context;
    unsigned off = (p * 0x1000u + 0x130) / 4;
#ifdef VDC_IFTU_LEVELS
    /* Only the CSC1 offset, matrix, and clamp registers of these two planes.
     * Never touch CSC0, enable bits, framebuffer registers or panel power. */
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (current[i] != target[i])
            r[off + i] = target[i];
#else
    for (unsigned i = 2; i <= 10; i++)
        if (current[i] != target[i])
            r[off + i] = target[i];
#endif
#ifdef VDC_POWER_HOST_TEST
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#else
    __asm__ volatile("dsb sy" ::: "memory");
#endif
    return 0;
}

int vdc_live_hardware_temperature(VdcLiveState *s, const VdcConfig *cfg, int temperature) {
    int enable = cfg->values[VDC_ENABLE];
    if (!enable && !s->owned)
        return VDC_LIVE_OK;
#ifdef VDC_SUITE
    uint32_t epoch = vdc_power_snapshot();
    if (VDC_POWER_PHASE(epoch) != VDC_POWER_ACTIVE)
        return VDC_LIVE_DEFERRED;
#endif
    if (ksceDisplayGetPrimaryHead() != 0)
        return s->owned ? VDC_LIVE_RESTORE_PENDING : VDC_LIVE_IO;
    SceKernelAllocMemBlockKernelOpt opt = {0};
    opt.size = sizeof(opt);
    opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PADDR;
    opt.paddr = 0xE5020000u;
    SceUID block =
        ksceKernelAllocMemBlock("VdcIftuLive", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_IO_RW, 0x3000, &opt);
    if (block < 0)
        return s->owned ? VDC_LIVE_RESTORE_PENDING : VDC_LIVE_IO;
    int rc = VDC_LIVE_IO;
    void *base = 0;
    if (ksceKernelGetMemBlockBase(block, &base) >= 0 && base) {
        uint32_t target[VDC_CSC_REGS];
        vdc_live_target_temperature(cfg, target, temperature);
#ifdef VDC_SUITE
        int intr;
        if (!wait_active_vblank(epoch) || ksceDisplayGetPrimaryHead() != 0 ||
            !vdc_power_mmio_enter(epoch, &intr))
            rc = VDC_LIVE_DEFERRED;
        else
#else
        if (ksceDisplayWaitVblankStartInternal(0) >= 0 && ksceDisplayGetPrimaryHead() == 0)
#endif
        {
            const VdcLiveIo io = {base, read_plane, replace_plane};
            rc = vdc_live_transaction(s, &io, enable, target);
#ifdef VDC_SUITE
            vdc_power_mmio_leave(intr);
#endif
        }
    }
    int freed = ksceKernelFreeMemBlock(block);
    if (freed < 0 && rc == VDC_LIVE_OK)
        rc = VDC_LIVE_IO;
    if (rc != VDC_LIVE_OK && rc != VDC_LIVE_DEFERRED && s->owned)
        rc = VDC_LIVE_RESTORE_PENDING;
    return rc;
}

int vdc_live_hardware(VdcLiveState *s, const VdcConfig *cfg) {
    return vdc_live_hardware_temperature(s, cfg, 0);
}
