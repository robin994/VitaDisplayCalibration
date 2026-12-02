#ifndef VDC_SUITE_STORE_H
#define VDC_SUITE_STORE_H
#include "suite.h"

/* User-mode only. Never invoke file I/O in a kernel syscall. */
int vdc_store_load(VdcSuiteRecord *r, int *slot, int strict);
int vdc_store_save(VdcSuiteRecord *r, int *slot);
int vdc_store_migrate(VdcConfig *cfg);
#ifdef VDC_QUICK_API
int vdc_store_custom_save(const VdcSuiteRecord *r);
#endif
int vdc_guard_present(void);
int vdc_guard_create(uint32_t token);
int vdc_guard_clear(uint32_t token);
int vdc_guard_reset(void);
#endif
