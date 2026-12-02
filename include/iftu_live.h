#ifndef VDC_IFTU_LIVE_H
#define VDC_IFTU_LIVE_H
#include "vdc.h"

enum VdcLiveResult {
    VDC_LIVE_OK,
    VDC_LIVE_FOREIGN,
    VDC_LIVE_IO,
    VDC_LIVE_RESTORE_PENDING,
    VDC_LIVE_DEFERRED
};

typedef struct {
    uint32_t previous[2][VDC_CSC_REGS], last[2][VDC_CSC_REGS];
    unsigned owned;
} VdcLiveState;

typedef struct {
    void *context;
    int (*read)(void *context, unsigned plane, uint32_t out[VDC_CSC_REGS]);
    int (*replace)(void *context, unsigned plane, const uint32_t expected[VDC_CSC_REGS],
                   const uint32_t target[VDC_CSC_REGS]);
} VdcLiveIo;

void vdc_live_target(const VdcConfig *cfg, uint32_t out[VDC_CSC_REGS]);
void vdc_live_target_temperature(const VdcConfig *cfg, uint32_t out[VDC_CSC_REGS], int temperature);
int vdc_live_target_valid(const uint32_t target[VDC_CSC_REGS]);
int vdc_live_transaction(VdcLiveState *state, const VdcLiveIo *io, int enable,
                         const uint32_t target[VDC_CSC_REGS]);
int vdc_live_hardware(VdcLiveState *state, const VdcConfig *cfg);
int vdc_live_hardware_temperature(VdcLiveState *state, const VdcConfig *cfg, int temperature);
#endif
