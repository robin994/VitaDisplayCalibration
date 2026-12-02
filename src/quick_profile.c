#include "quick_profile.h"

int vdc_quick_request(int profile, const VdcConfig *base, const VdcConfig *custom, VdcConfig *out) {
    if (!vdc_validate_value(VDC_PROFILE, profile) || !vdc_config_valid(base))
        return -1;
    if (profile == VDC_CUSTOM) {
        if (!custom || !vdc_config_valid(custom) || custom->values[VDC_PROFILE] != VDC_CUSTOM)
            return -1;
        *out = *custom;
    } else {
        *out = *base;
        if (vdc_set_value(out, VDC_PROFILE, profile) < 0)
            return -1;
    }
    out->values[VDC_ENABLE] = profile != VDC_ORIGINAL;
    out->values[VDC_STATUS] = VDC_PENDING;
    out->values[VDC_INVERT] = 0;
    return vdc_config_valid(out) ? 0 : -1;
}
