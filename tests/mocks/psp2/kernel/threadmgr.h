#ifndef TEST_THREADMGR_H
#define TEST_THREADMGR_H
typedef int SceUID;
int sceKernelCreateMutex(const char *, unsigned, int, const void *);
int sceKernelDeleteMutex(SceUID);
int sceKernelLockMutex(SceUID, int, void *);
int sceKernelUnlockMutex(SceUID, int);
int sceKernelDelayThread(unsigned);
#endif
