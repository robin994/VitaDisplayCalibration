#ifndef TEST_FCNTL_H
#define TEST_FCNTL_H
#include <psp2/kernel/threadmgr.h>
#define SCE_O_RDONLY 1
#define SCE_O_WRONLY 2
#define SCE_O_EXCL 0x800
#define SCE_O_CREAT 0x200
#define SCE_O_APPEND 0x100
int sceIoOpen(const char *, int, int);
int sceIoWrite(int, const void *, unsigned);
int sceIoClose(int);
int sceIoRemove(const char *);
int sceIoSync(const char *, unsigned);
int sceIoSyncByFd(int, int);
#endif
