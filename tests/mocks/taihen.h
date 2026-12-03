#ifndef TEST_KERNEL_TAIHEN_H
#define TEST_KERNEL_TAIHEN_H
#include <psp2kern/kernel/cpu.h>
#define KERNEL_PID 0x10005
typedef int (*TestDispatch)(SceBool, SceUInt32, void *, SceUID *);
typedef TestDispatch tai_hook_ref_t;
#define TAI_CONTINUE(type, ref, ...) ((ref)(__VA_ARGS__))
SceUID taiHookFunctionExportForKernel(SceUID, tai_hook_ref_t *, const char *, uint32_t, uint32_t,
                                      const void *);
#endif
