#ifndef VDC_QUICK_MENU_VISIBILITY_H
#define VDC_QUICK_MENU_VISIBILITY_H

/* Settings-only registry key. Never send this key to the kernel. Keep this
 * preference independent of the selected profile and its boot transaction. */
#define VDC_QM_VISIBLE 167
#define VDC_QM_HIDDEN_PATH "ux0:data/vdc-quickmenu.hidden"

/* A missing marker means visible (including upgrades). Errors fail closed. */
int vdc_qm_visible(void);
int vdc_qm_set_visible(int visible);
#endif
