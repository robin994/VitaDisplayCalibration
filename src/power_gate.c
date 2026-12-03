/* Wrap the documented native system event dispatcher, not a firmware offset.
 * Gate BEFORE any registered driver handler runs and preserve the original
 * return value and arguments exactly. No MMIO or I/O in the hook itself. */
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/display.h>
#include <taihen.h>
#include "power_lifecycle.h"

int module_get_export_func(SceUID pid, const char *name, uint32_t library, uint32_t function,
                           uintptr_t *address);
static SceKernelIntrStatus (*enter_lock)(SceKernelSpinlock *);
static void (*leave_lock)(SceKernelSpinlock *, SceKernelIntrStatus);
static SceKernelSpinlock gate_lock;
static VdcPowerLifecycle lifecycle;
static uint32_t published;
static tai_hook_ref_t dispatch_ref;
static SceUID hook_id = -1;

static void publish(void) {
    __atomic_store_n(&published, lifecycle.word, __ATOMIC_RELEASE);
}

uint32_t vdc_power_snapshot(void) {
    return __atomic_load_n(&published, __ATOMIC_ACQUIRE);
}

int vdc_power_active(void) {
    return VDC_POWER_PHASE(vdc_power_snapshot()) == VDC_POWER_ACTIVE;
}

int vdc_power_installed(void) {
    return hook_id >= 0;
}

static int dispatch_hook(SceBool resume, SceUInt32 event_id, void *event_param,
                         SceUID *failed_handler_id) {
    SceKernelIntrStatus intr = enter_lock(&gate_lock);
    vdc_power_event_begin(&lifecycle, resume);
    publish();
    leave_lock(&gate_lock, intr);
    int result = TAI_CONTINUE(int, dispatch_ref, resume, event_id, event_param, failed_handler_id);
    intr = enter_lock(&gate_lock);
    vdc_power_event_end(&lifecycle, result);
    publish();
    leave_lock(&gate_lock, intr);
    return result;
}

int vdc_power_install(void) {
    uintptr_t enter = 0, leave = 0;
    if (module_get_export_func(KERNEL_PID, "SceSysmem", 0x40ECDB0Eu, 0xD32ACE9Eu, &enter) < 0 ||
        module_get_export_func(KERNEL_PID, "SceSysmem", 0x40ECDB0Eu, 0x7BB9D5DFu, &leave) < 0 ||
        !enter || !leave)
        return -1;
    enter_lock = (SceKernelIntrStatus (*)(SceKernelSpinlock *))enter;
    leave_lock = (void (*)(SceKernelSpinlock *, SceKernelIntrStatus))leave;
    /* The worker installs this once before accepting any display request.
     * If installation fails, published remains UNAVAILABLE (fail closed). */
    lifecycle.word = VDC_POWER_ACTIVE;
    hook_id = taiHookFunctionExportForKernel(KERNEL_PID, &dispatch_ref, "SceSysmem", 0x7290B21Cu,
                                             0xD4622EA8u, dispatch_hook);
    if (hook_id < 0)
        return hook_id;
    SceKernelIntrStatus intr = enter_lock(&gate_lock);
    publish();
    leave_lock(&gate_lock, intr);
    return 0;
}

int vdc_power_mmio_enter(uint32_t expected, int *intr) {
    if (VDC_POWER_PHASE(expected) != VDC_POWER_ACTIVE || !enter_lock || !leave_lock)
        return 0;
    *intr = enter_lock(&gate_lock);
    if (lifecycle.word == expected && vdc_power_snapshot() == expected)
        return 1;
    leave_lock(&gate_lock, *intr);
    return 0;
}

void vdc_power_mmio_leave(int intr) {
    leave_lock(&gate_lock, intr);
}

/* The single VDC worker samples only while the native resume dispatcher has
 * returned. Every subsequent event invalidates the samples. */
int vdc_power_poll(VdcPowerSettle *settle) {
    uint32_t word = vdc_power_snapshot();
    if (vdc_power_sample_due(settle, word)) {
        int head = ksceDisplayGetPrimaryHead();
        int count =
            head == 0 && vdc_power_snapshot() == word ? ksceDisplayGetVcountInternal(0) : -1;
        if (vdc_power_snapshot() == word && vdc_power_settle_sample(settle, word, head, count)) {
            SceKernelIntrStatus intr = enter_lock(&gate_lock);
            if (lifecycle.word == word && !lifecycle.depth) {
                lifecycle.word = (word & ~3u) | VDC_POWER_ACTIVE;
                publish();
            }
            leave_lock(&gate_lock, intr);
        }
    }
    return vdc_power_active();
}
