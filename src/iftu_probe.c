#include "iftu_probe.h"
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/display.h>

/* Same documented handheld bus register addresses as vita-libbaremetal.
 * A read-only mapping and volatile const accesses make writes impossible
 * in this probe; no code from the experimental write backend is linked. */
int vdc_iftu_probe(uint32_t out[VDC_PROBE_WORDS]) {
    for (int i = 0; i < VDC_PROBE_WORDS; i++)
        out[i] = 0xffffffffu;
    out[0] = 1;
    int head = ksceDisplayGetPrimaryHead();
    out[2] = (uint32_t)head;
    if (head != 0) {
        out[1] = (uint32_t)-1;
        return -1;
    }
    out[0] = 2;
    SceKernelAllocMemBlockKernelOpt opt = {0};
    opt.size = sizeof(opt);
    opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PADDR;
    opt.paddr = 0xE5020000u;
    SceUID block =
        ksceKernelAllocMemBlock("VdcIftuRead", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_IO_R, 0x3000, &opt);
    if (block < 0) {
        out[1] = (uint32_t)block;
        return -1;
    }
    out[0] = 3;
    void *base = 0;
    int rc = ksceKernelGetMemBlockBase(block, &base);
    if (rc < 0 || !base) {
        out[1] = (uint32_t)(rc < 0 ? rc : -1);
        ksceKernelFreeMemBlock(block);
        return -1;
    }
    out[0] = 4;
    rc = ksceDisplayWaitVblankStartInternal(0);
    if (rc < 0 || ksceDisplayGetPrimaryHead() != 0) {
        out[1] = (uint32_t)(rc < 0 ? rc : -1);
        ksceKernelFreeMemBlock(block);
        return -1;
    }
    const volatile uint32_t *regs = (const volatile uint32_t *)base;
    out[0] = 5;
    out[3] = regs[0x2000 / 4];
    if (!(out[3] & 1u)) {
        out[1] = (uint32_t)-1;
        ksceKernelFreeMemBlock(block);
        return -1;
    }
    out[0] = 6;
    out[36] = 0;
    for (unsigned p = 0; p < 2; p++) {
        unsigned off = p * 0x1000u;
        out[4 + p] = regs[(off + 0x100) / 4];
        for (unsigned i = 0; i < VDC_CSC_REGS; i++)
            out[6 + p * VDC_CSC_REGS + i] = regs[(off + 0x130) / 4 + i];
        if (out[4 + p] == 1u && vdc_csc_state_valid(out + 6 + p * VDC_CSC_REGS))
            out[36] |= 1u << p;
    }
    rc = ksceKernelFreeMemBlock(block);
    out[0] = 7;
    out[1] = (uint32_t)rc;
    return rc < 0 ? -1 : 0;
}
