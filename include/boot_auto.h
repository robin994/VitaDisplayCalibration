#ifndef VDC_BOOT_AUTO_H
#define VDC_BOOT_AUTO_H
#include "boot_read.h"

#define VDC_AUTO_GUARD "ux0:data/vdc-auto-default.pending"
#define VDC_AUTO_REPORT "ux0:data/vdc-auto-default.result"
#define VDC_AUTO_REPORT_MAGIC 0x41434456u

enum VdcAutoKey {
    VDC_AUTO_STATUS = 151,
    VDC_AUTO_CANCEL,
    VDC_AUTO_READY_STATUS = 154,
    VDC_AUTO_READY_SAMPLES
};

enum VdcAutoStatus {
    VDC_AUTO_WAIT,
    VDC_AUTO_CHECK,
    VDC_AUTO_OFF,
    VDC_AUTO_APPLY,
    VDC_AUTO_DONE,
    VDC_AUTO_BLOCKED,
    VDC_AUTO_ERROR,
    VDC_AUTO_SKIPPED
};

enum VdcAutoPhase {
    VDC_AUTO_PHASE_START = 1,
    VDC_AUTO_PHASE_GUARD_OPEN,
    VDC_AUTO_PHASE_GUARD_SYNC,
    VDC_AUTO_PHASE_GUARD_ERROR,
    VDC_AUTO_PHASE_GUARD_OK,
    VDC_AUTO_PHASE_APPLY,
    VDC_AUTO_PHASE_HW_RESULT,
    VDC_AUTO_PHASE_RECHECK,
    VDC_AUTO_PHASE_CLEAR,
    VDC_AUTO_PHASE_DONE,
    VDC_AUTO_PHASE_ERROR
};

typedef struct {
    uint32_t magic, sequence;
    int32_t phase, detail, profile, temperature, status, enabled;
} VdcAutoReport;

typedef struct {
    int (*read)(const char *path, VdcSuiteRecord *r);
    int (*create)(const char *path, const VdcSuiteRecord *r);
    int (*remove)(const char *path);
} VdcAutoIo;

/* The saved profile, not an old opt-in flag or transient ENABLE, is the source
 * of truth. Original colors mean no display write. */
int vdc_auto_request(const VdcSuiteRecord *saved, VdcConfig *request);
int vdc_auto_begin(const VdcAutoIo *io, const VdcSuiteRecord *saved, int *detail);
int vdc_auto_finish(const VdcAutoIo *io, const VdcSuiteRecord *saved);
#endif
