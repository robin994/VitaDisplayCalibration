#include <psp2/io/fcntl.h>
#include "quick_menu_visibility.h"

#define NOT_FOUND ((int)0x80010002u)

int vdc_qm_visible(void) {
    SceUID fd = sceIoOpen(VDC_QM_HIDDEN_PATH, SCE_O_RDONLY, 0);
    if (fd == NOT_FOUND)
        return 1;
    if (fd < 0)
        return -1;
    return sceIoClose(fd) >= 0 ? 0 : -1;
}

#ifndef VDC_QM_READ_ONLY
int vdc_qm_set_visible(int visible) {
    if (visible != 0 && visible != 1)
        return -1;
    int current = vdc_qm_visible();
    if (current < 0)
        return current;
    if (current == visible)
        return 0;
    if (visible) {
        if (sceIoRemove(VDC_QM_HIDDEN_PATH) < 0)
            return -1;
    } else {
        /* Presence alone disables the UI, even after an interrupted write. */
        SceUID fd = sceIoOpen(VDC_QM_HIDDEN_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0666);
        if (fd < 0)
            return fd;
        const unsigned char marker = 1;
        int n = sceIoWrite(fd, &marker, sizeof(marker));
        int sync = n == sizeof(marker) ? sceIoSyncByFd(fd, 0) : -1;
        int close = sceIoClose(fd);
        if (n != sizeof(marker) || sync < 0 || close < 0)
            return -1;
    }
    if (sceIoSync("ux0:", 0) < 0)
        return -1;
    return vdc_qm_visible() == visible ? 0 : -1;
}
#endif
