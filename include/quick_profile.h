#ifndef VDC_QUICK_PROFILE_H
#define VDC_QUICK_PROFILE_H
#include "suite.h"

#define VDC_CUSTOM_A "ux0:data/vdc-custom-a.cfg"
#define VDC_CUSTOM_B "ux0:data/vdc-custom-b.cfg"

enum VdcQuickKey {
    VDC_QUICK_PROFILE = 160,
    VDC_QUICK_SELECT,
    VDC_QUICK_STATUS,
    VDC_QUICK_CUSTOM_AVAILABLE,
    VDC_QUICK_REVISION,
    VDC_QUICK_EDIT_BEGIN,
    VDC_QUICK_EDIT_END
};

enum VdcQuickStatus {
    VDC_QUICK_IDLE,
    VDC_QUICK_PENDING,
    VDC_QUICK_APPLIED,
    VDC_QUICK_ERROR,
    VDC_QUICK_SAVE_ERROR,
    VDC_QUICK_BUSY
};

int vdc_quick_request(int profile, const VdcConfig *base, const VdcConfig *custom, VdcConfig *out);
#endif
