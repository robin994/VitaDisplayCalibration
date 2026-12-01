#ifndef VDC_USER_PERSIST_H
#define VDC_USER_PERSIST_H
int vdc_user_init(void);
void vdc_user_fini(void);
int vdc_user_restore(void);
int vdc_user_get(int key);
int vdc_user_set(int key, int value);
#endif
