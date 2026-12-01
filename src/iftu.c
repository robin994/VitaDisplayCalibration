#include "iftu_backend.h"
#ifndef VDC_HOST_TEST
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/display.h>
#endif

/* Handheld display bus only. Documented by vita-libbaremetal; never touch
 * IFTU2 (offscreen), HDMI, CSC0 (input-format conversion), or panel LUTs. */
#define IFTU_PHYS 0xE5020000u
#define IFTU_MAP_SIZE 0x3000u
#define IFTU_BUS_CONTROL 0x2000u
#define IFTU_PLANE_STRIDE 0x1000u
#define IFTU_CSC_CONTROL 0x100u
#define IFTU_CSC1_STATE 0x130u
#ifndef VDC_HOST_TEST
static SceUID block = -1;
#else
static int host_head;

static int ksceDisplayGetPrimaryHead(void) {
    return host_head;
}
#endif
static volatile uint32_t *regs;

typedef struct {
    int owned;
    uint32_t base[VDC_CSC_REGS], last[VDC_CSC_REGS];
} Plane;

static Plane planes[2];
#ifdef VDC_HOST_TEST
void vdc_test_bind_regs(volatile uint32_t *base, int head) {
    regs = base;
    host_head = head;
}
#endif

static int same(const uint32_t *a, const uint32_t *b) {
    for (int i = 0; i < VDC_CSC_REGS; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static void copy(uint32_t *a, const uint32_t *b) {
    for (int i = 0; i < VDC_CSC_REGS; i++)
        a[i] = b[i];
}

static uint32_t read_reg(unsigned offset) {
    return regs[offset / 4];
}

static void read_matrix(unsigned offset, uint32_t *m) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        m[i] = read_reg(offset + 4 * i);
}

static void write_matrix(unsigned offset, const uint32_t *m) {
    for (unsigned i = 0; i < VDC_CSC_REGS; i++)
        if (regs[(offset + 4 * i) / 4] != m[i])
            regs[(offset + 4 * i) / 4] = m[i];
#ifndef VDC_HOST_TEST
    __asm__ volatile("dsb sy" ::: "memory");
#endif
}

static int map(void) {
    if (regs)
        return 0;
#ifdef VDC_HOST_TEST
    return -1;
#else
    SceKernelAllocMemBlockKernelOpt opt = {0};
    opt.size = sizeof(opt);
    opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PADDR;
    opt.paddr = IFTU_PHYS;
    SceUID id = ksceKernelAllocMemBlock("VdcIftu", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_IO_RW,
                                        IFTU_MAP_SIZE, &opt);
    if (id < 0)
        return -1;
    void *base = 0;
    if (ksceKernelGetMemBlockBase(id, &base) < 0 || !base) {
        ksceKernelFreeMemBlock(id);
        return -1;
    }
    block = id;
    regs = (volatile uint32_t *)base;
    return 0;
#endif
}

static int active(void) {
    return regs && ksceDisplayGetPrimaryHead() == 0 && (read_reg(IFTU_BUS_CONTROL) & 1u);
}

int vdc_hw_owned(void) {
    return planes[0].owned || planes[1].owned;
}

int vdc_hw_apply(const VdcMatrix *m) {
    if (ksceDisplayGetPrimaryHead() != 0 || map() < 0)
        return VDC_UNSUPPORTED;
    if (!active())
        return VDC_PENDING;
    int count = 0;
    for (unsigned p = 0; p < 2; p++) {
        unsigned po = p * IFTU_PLANE_STRIDE;
        Plane *s = &planes[p];
        uint32_t current[VDC_CSC_REGS], next[VDC_CSC_REGS], verify[VDC_CSC_REGS];
        /* Never enable a disabled native CSC or change its routing. */
        if (read_reg(po + IFTU_CSC_CONTROL) != 1u)
            continue;
        read_matrix(po + IFTU_CSC1_STATE, current);
        if (!s->owned || !same(current, s->last)) {
            s->owned = 0;
            if (!vdc_csc_state_valid(current))
                continue;
            copy(s->base, current);
        }
        vdc_compose_state(m, s->base, next);
        if (same(current, next)) {
            if (s->owned)
                copy(s->last, next);
            count++;
            continue;
        }
        write_matrix(po + IFTU_CSC1_STATE, next);
        read_matrix(po + IFTU_CSC1_STATE, verify);
        if (!same(next, verify)) {
            /* Best-effort rollback on the same active plane. */
            write_matrix(po + IFTU_CSC1_STATE, s->base);
            read_matrix(po + IFTU_CSC1_STATE, verify);
            s->owned = !same(verify, s->base);
            copy(s->last, verify);
            return VDC_HW_ERROR;
        }
        copy(s->last, next);
        s->owned = !same(next, s->base);
        count++;
    }
    return count ? VDC_APPLIED : VDC_UNSUPPORTED;
}

int vdc_hw_restore(void) {
    if (!vdc_hw_owned())
        return VDC_DISABLED;
    if (!active())
        return VDC_PENDING;
    for (unsigned p = 0; p < 2; p++) {
        Plane *s = &planes[p];
        unsigned po = p * IFTU_PLANE_STRIDE;
        uint32_t current[VDC_CSC_REGS], verify[VDC_CSC_REGS];
        if (!s->owned)
            continue;
        /* If a different driver changed the matrix, do not overwrite it. */
        read_matrix(po + IFTU_CSC1_STATE, current);
        if (!same(current, s->last)) {
            s->owned = 0;
            continue;
        }
        if (read_reg(po + IFTU_CSC_CONTROL) != 1u)
            continue;
        write_matrix(po + IFTU_CSC1_STATE, s->base);
        read_matrix(po + IFTU_CSC1_STATE, verify);
        if (!same(verify, s->base)) {
            copy(s->last, verify);
            return VDC_HW_ERROR;
        }
        s->owned = 0;
    }
    return vdc_hw_owned() ? VDC_PENDING : VDC_DISABLED;
}

void vdc_hw_close(void) {
    if (vdc_hw_owned())
        return;
#ifndef VDC_HOST_TEST
    if (block >= 0)
        ksceKernelFreeMemBlock(block);
    block = -1;
#endif
    regs = 0;
}
