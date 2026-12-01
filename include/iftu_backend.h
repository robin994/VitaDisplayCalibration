#ifndef VDC_IFTU_BACKEND_H
#define VDC_IFTU_BACKEND_H
#include "vdc.h"
/* All calls must run in a kernel thread, serialized, during active display vblank. */
int vdc_hw_apply(const VdcMatrix *matrix);
int vdc_hw_restore(void);
int vdc_hw_owned(void);
void vdc_hw_close(void);
#endif
