#ifndef VDC_BOOT_READ_H
#define VDC_BOOT_READ_H
#include "suite.h"

/* Diagnostic only. No path from this result to a hardware request. */
enum VdcBootReadKey {
    VDC_BOOT_READ_STATUS = 140,
    VDC_BOOT_READ_SLOT,
    VDC_BOOT_READ_SEQUENCE_LO,
    VDC_BOOT_READ_SEQUENCE_HI,
    VDC_BOOT_READ_A_LO,
    VDC_BOOT_READ_A_HI,
    VDC_BOOT_READ_B_LO,
    VDC_BOOT_READ_B_HI
};

enum VdcBootReadStatus { VDC_READ_WAITING, VDC_READ_RUNNING, VDC_READ_OK, VDC_READ_ERROR };

#define VDC_READ_MISSING ((int32_t)0x80010002u)
#define VDC_READ_INVALID (-2)

typedef struct {
    int status, slot;
    uint32_t sequence;
    int32_t error[2];
} VdcBootReadResult;

/* Reader must return zero only for an exact-length record; a missing file
 * is distinguished from every other error. Selection never changes cfg. */
typedef int (*VdcReadRecord)(int slot, VdcSuiteRecord *r);
void vdc_boot_read(VdcReadRecord read_record, VdcBootReadResult *out);
int vdc_boot_read_get(const VdcBootReadResult *result, int key);
#endif
