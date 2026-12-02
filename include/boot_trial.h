#ifndef VDC_BOOT_TRIAL_H
#define VDC_BOOT_TRIAL_H
#include "boot_read.h"

#define VDC_TRIAL_ARMED "ux0:data/vdc-auto-v4.cfg"
#define VDC_TRIAL_PENDING "ux0:data/vdc-auto-v4.pending"

/* A separate copy of the consent is renamed through these diagnostic
 * phases. The real pending guard is never removed by the kernel. */
enum VdcTrialPhase {
    VDC_PHASE_ARMED, VDC_PHASE_RENAME_ERROR, VDC_PHASE_RENAMED,
    VDC_PHASE_SYNC_ERROR, VDC_PHASE_SYNCED, VDC_PHASE_VERIFY_ERROR,
    VDC_PHASE_VALIDATED, VDC_PHASE_SKIPPED, VDC_PHASE_APPLYING,
    VDC_PHASE_APPLIED, VDC_PHASE_HW_FOREIGN, VDC_PHASE_HW_IO,
    VDC_PHASE_HW_RESTORE, VDC_PHASE_HW_DEFERRED, VDC_PHASE_INVALID,
    VDC_PHASE_COUNT
};
const char *vdc_trial_phase_path(int phase);

enum VdcTrialKey {
    VDC_TRIAL_ARM = 150,
    VDC_TRIAL_STATUS,
    VDC_TRIAL_CANCEL,
    VDC_TRIAL_RESTORE_HOLD,
    VDC_TRIAL_READY_STATUS,
    VDC_TRIAL_READY_SAMPLES
};

enum VdcTrialStatus {
    VDC_TRIAL_WAIT,
    VDC_TRIAL_CHECK,
    VDC_TRIAL_OFF,
    VDC_TRIAL_APPLY,
    VDC_TRIAL_DONE,
    VDC_TRIAL_BLOCKED,
    VDC_TRIAL_ERROR,
    VDC_TRIAL_SKIPPED
};

typedef struct {
    int (*read)(const char *path, VdcSuiteRecord *r);
    int (*consume)(void); /* Rename armed -> pending, then sync the mount. */
} VdcTrialIo;

int vdc_trial_matches(const VdcSuiteRecord *ticket, const VdcSuiteRecord *saved);
int vdc_trial_prepare(const VdcTrialIo *io, const VdcSuiteRecord *saved, VdcConfig *request);
/* Settings-only file operations. */
int vdc_trial_store_armed(void);
int vdc_trial_store_arm(const VdcConfig *cfg, uint32_t sequence);
int vdc_trial_store_disarm(void);
#endif
