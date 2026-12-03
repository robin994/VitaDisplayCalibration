#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <psp2kern/kernel/sysmem.h>
#include <taihen.h>
#include "iftu_live.h"
#include "power_lifecycle.h"

static TestDispatch hooked;
static uint32_t regs[0x3000 / 4];
static const uint32_t identity[VDC_CSC_REGS] = {0, 0, 512, 0,    0, 0,    512, 0,
                                                0, 0, 512, 1023, 0, 1023, 0};
static int spin, head, vcount, stalled, native_result, calls, maps, live_block, interrupt_on_delay;
static int expected_resume, expected_event;
static int expected_param;
static SceUID expected_failure;
static int enter_count, leave_count, fail_resolve, fail_hook;

static SceKernelIntrStatus acquire(SceKernelSpinlock *s) {
    assert(!spin && !*s);
    *s = spin = 1;
    enter_count++;
    return 42;
}

static void release(SceKernelSpinlock *s, SceKernelIntrStatus i) {
    assert(spin && *s && i == 42);
    *s = spin = 0;
    leave_count++;
}

static int original(SceBool resume, SceUInt32 event, void *param, SceUID *failed) {
    assert(!spin && resume == expected_resume && event == (unsigned)expected_event &&
           param == &expected_param && failed == &expected_failure);
    assert(!vdc_power_active() && VDC_POWER_PHASE(vdc_power_snapshot()) == VDC_POWER_BLOCKED);
    int intr;
    assert(!vdc_power_mmio_enter(vdc_power_snapshot(), &intr));
    calls++;
    return native_result;
}

int module_get_export_func(SceUID pid, const char *name, uint32_t lib, uint32_t fn,
                           uintptr_t *out) {
    assert(pid == KERNEL_PID && !strcmp(name, "SceSysmem") && lib == 0x40ECDB0E);
    if (fail_resolve)
        return -1;
    if (fn == 0xD32ACE9E)
        *out = (uintptr_t)acquire;
    else {
        assert(fn == 0x7BB9D5DF);
        *out = (uintptr_t)release;
    }
    return 0;
}

SceUID taiHookFunctionExportForKernel(SceUID pid, tai_hook_ref_t *ref, const char *name,
                                      uint32_t lib, uint32_t fn, const void *func) {
    assert(pid == KERNEL_PID && !strcmp(name, "SceSysmem") && lib == 0x7290B21C &&
           fn == 0xD4622EA8);
    if (fail_hook)
        return -2;
    *ref = original;
    hooked = (TestDispatch)func;
    return 123;
}

static void event(int resume, int rc) {
    expected_resume = resume;
    expected_event = 0x400000;
    native_result = rc;
    assert(hooked(resume, (unsigned)expected_event, &expected_param, &expected_failure) == rc);
}

int ksceDisplayGetPrimaryHead(void) {
    assert(!spin && VDC_POWER_PHASE(vdc_power_snapshot()) >= VDC_POWER_SETTLING);
    return head;
}

int ksceDisplayGetVcountInternal(int h) {
    assert(!spin && h == 0 && VDC_POWER_PHASE(vdc_power_snapshot()) >= VDC_POWER_SETTLING);
    return stalled ? vcount : ++vcount;
}

int ksceKernelDelayThread(unsigned us) {
    assert(!spin && us == 1000);
    if (interrupt_on_delay) {
        interrupt_on_delay = 0;
        event(0, 0);
    }
    return 0;
}

SceUID ksceKernelAllocMemBlock(const char *name, unsigned type, unsigned size,
                               SceKernelAllocMemBlockKernelOpt *opt) {
    (void)name;
    (void)type;
    assert(!spin && vdc_power_active() && !live_block && size == sizeof(regs) &&
           opt->paddr == 0xE5020000u);
    maps++;
    live_block = 1;
    return 14;
}

int ksceKernelGetMemBlockBase(SceUID b, void **p) {
    assert(!spin && live_block && b == 14);
    *p = regs;
    return 0;
}

int ksceKernelFreeMemBlock(SceUID b) {
    assert(!spin && live_block && b == 14);
    live_block = 0;
    return 0;
}

static uint32_t *plane(unsigned p) {
    return regs + (p * 0x1000u + 0x130) / 4;
}

static void reset_plane(unsigned p) {
    memcpy(plane(p), identity, sizeof(identity));
}

static void settle(VdcPowerSettle *s) {
    for (unsigned i = 0; i < VDC_POWER_POLL_TICKS * VDC_POWER_SAMPLES - 1; i++)
        assert(!vdc_power_poll(s));
    assert(vdc_power_poll(s));
}

int main(int argc, char **argv) {
    if (argc > 1) {
        fail_resolve = !strcmp(argv[1], "resolve");
        fail_hook = !strcmp(argv[1], "hook");
        assert(vdc_power_install() < 0 && !vdc_power_active() && !vdc_power_installed() && !hooked);
        VdcLiveState state = {0};
        VdcConfig cfg;
        vdc_defaults(&cfg);
        cfg.values[VDC_ENABLE] = 1;
        assert(vdc_live_hardware(&state, &cfg) == VDC_LIVE_DEFERRED && !maps);
        puts("PASS: power API/hook failure refuses MMIO");
        return 0;
    }
    assert(vdc_power_install() == 0 && hooked && vdc_power_active());
    regs[0x2000 / 4] = 1;
    regs[0x100 / 4] = regs[0x1100 / 4] = 1;
    reset_plane(0);
    reset_plane(1);
    VdcConfig cfg;
    vdc_defaults(&cfg);
    assert(vdc_set_value(&cfg, VDC_PROFILE, VDC_WARM) == 0);
    cfg.values[VDC_ENABLE] = 1;
    VdcLiveState hw = {0};
    VdcPowerSettle s = {0};
    uint32_t target[VDC_CSC_REGS];
    vdc_live_target(&cfg, target);
    assert(vdc_live_hardware(&hw, &cfg) == VDC_LIVE_OK && hw.owned == 3 && maps == 1);
    assert(!memcmp(plane(0), target, sizeof(target)) && !memcmp(plane(1), target, sizeof(target)));
    uint32_t active = vdc_power_snapshot();
    event(0, 0);
    int intr;
    assert(!vdc_power_mmio_enter(active, &intr));
    assert(vdc_live_hardware(&hw, &cfg) == VDC_LIVE_DEFERRED && maps == 1 && hw.owned == 3);
    reset_plane(0); /* OS reset only one plane while suspended. */
    event(1, 0);
    assert(vdc_live_hardware(&hw, &cfg) == VDC_LIVE_DEFERRED && maps == 1);
    settle(&s);
    assert(vdc_power_needs_restore(active, vdc_power_snapshot(), 1, hw.owned));
    assert(!vdc_power_mmio_enter(active, &intr));
    assert(vdc_live_hardware(&hw, &cfg) == VDC_LIVE_OK && maps == 2 && hw.owned == 3);
    assert(!memcmp(plane(0), target, sizeof(target)) && !memcmp(plane(1), target, sizeof(target)));
    /* Simulate a power event exactly during the wait for the next vblank. */
    assert(vdc_set_value(&cfg, VDC_PROFILE, VDC_COOL) == 0);
    cfg.values[VDC_ENABLE] = 1;
    interrupt_on_delay = 1;
    assert(vdc_live_hardware(&hw, &cfg) == VDC_LIVE_DEFERRED && maps == 3 && hw.owned == 3 &&
           !live_block);
    assert(!memcmp(plane(0), target, sizeof(target)) && !memcmp(plane(1), target, sizeof(target)));
    event(1, 0);
    settle(&s);
    vdc_live_target(&cfg, target);
    assert(vdc_live_hardware(&hw, &cfg) == VDC_LIVE_OK && maps == 4 && hw.owned == 3);
    assert(!memcmp(plane(0), target, sizeof(target)));
    /* Foreign native matrix is never overwritten after wake. */
    event(0, 0);
    plane(1)[2] = 500;
    event(1, 0);
    settle(&s);
    assert(vdc_live_hardware(&hw, &cfg) == VDC_LIVE_FOREIGN && !hw.owned && plane(1)[2] == 500);
    cfg.values[VDC_ENABLE] = 0;
    int old_maps = maps;
    event(0, 0);
    event(1, 0);
    settle(&s);
    assert(vdc_live_hardware(&hw, &cfg) == VDC_LIVE_OK && maps == old_maps);
    event(0, 0);
    event(1, -9);
    assert(!vdc_power_poll(&s));
    assert(!vdc_power_active());
    assert(calls == 10 && enter_count == leave_count && !spin);
    puts(
        "PASS: actual gate and MMIO wrapper, native args/results, no driver calls inside spinlock, no mapping while sleeping, partial CSC reset, interrupted apply, foreign matrix, disabled resume");
    return 0;
}
