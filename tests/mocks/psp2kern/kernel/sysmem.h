#ifndef TEST_KERN_SYSMEM_H
#define TEST_KERN_SYSMEM_H
#include "cpu.h"
#define SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PADDR 0x200000
#define SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_IO_RW 0x20100206

typedef struct {
    unsigned size, attr, paddr;
} SceKernelAllocMemBlockKernelOpt;

SceUID ksceKernelAllocMemBlock(const char *, unsigned, unsigned, SceKernelAllocMemBlockKernelOpt *);
int ksceKernelGetMemBlockBase(SceUID, void **);
int ksceKernelFreeMemBlock(SceUID);
#endif
