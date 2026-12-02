#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "quick_profile.h"

int main(void) {
    VdcConfig base, custom, request;
    vdc_defaults(&base);
    custom = base;
    assert(vdc_set_value(&custom, VDC_TEMP, 4250) == 0);
    assert(vdc_set_value(&custom, VDC_SAT, 125) == 0);
    assert(custom.values[VDC_PROFILE] == VDC_CUSTOM);
    for (int p = VDC_ORIGINAL; p <= VDC_CUSTOM; p++) {
        assert(vdc_quick_request(p, &base, &custom, &request) == 0);
        assert(vdc_config_valid(&request));
        assert(request.values[VDC_PROFILE] == p);
        assert(request.values[VDC_ENABLE] == (p != VDC_ORIGINAL));
        assert(request.values[VDC_STATUS] == VDC_PENDING);
        if (p == VDC_CUSTOM)
            assert(request.values[VDC_TEMP] == 4250 && request.values[VDC_SAT] == 125);
        if (p == VDC_WARM)
            assert(request.values[VDC_TEMP] == 4500);
        if (p == VDC_COOL)
            assert(request.values[VDC_TEMP] == 8500);
    }
    assert(vdc_quick_request(VDC_CUSTOM, &base, 0, &request) < 0);
    assert(vdc_quick_request(VDC_CUSTOM, &base, &base, &request) < 0);
    assert(vdc_quick_request(-1, &base, &custom, &request) < 0);
    assert(vdc_quick_request(7, &base, &custom, &request) < 0);
    custom.values[VDC_TEMP] = -1;
    assert(vdc_quick_request(VDC_CUSTOM, &base, &custom, &request) < 0);
    puts(
        "PASS: all seven quick profiles, automatic activation, original reset, preserved custom and invalid-input rejection");
    return 0;
}
