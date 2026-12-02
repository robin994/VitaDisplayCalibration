#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <psp2/io/fcntl.h>
#include "quick_menu_visibility.h"
#define NOT_FOUND ((int)0x80010002u)
static int marker, opened, write_fail, read_fail, sync_fail, remove_fail, calls;

int sceIoOpen(const char *path, int flags, int mode) {
    (void)mode;
    assert(!strcmp(path, VDC_QM_HIDDEN_PATH));
    assert(!opened);
    if (flags == SCE_O_RDONLY) {
        if (read_fail)
            return -10;
        if (!marker)
            return NOT_FOUND;
    } else {
        assert(flags == (SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL));
        if (marker)
            return -11;
        marker = 1;
        calls++;
    }
    opened = 1;
    return 10;
}

int sceIoWrite(int fd, const void *data, unsigned len) {
    assert(opened && fd == 10 && len == 1 && *(const unsigned char *)data == 1);
    return write_fail ? -1 : 1;
}

int sceIoClose(int fd) {
    assert(opened && fd == 10);
    opened = 0;
    return 0;
}

int sceIoRemove(const char *path) {
    assert(!strcmp(path, VDC_QM_HIDDEN_PATH) && marker && !opened);
    if (remove_fail)
        return -1;
    marker = 0;
    calls++;
    return 0;
}

int sceIoSync(const char *device, unsigned flags) {
    assert(!strcmp(device, "ux0:") && !flags);
    return sync_fail ? -1 : 0;
}

int sceIoSyncByFd(int fd, int flags) {
    assert(fd == 10 && !flags && opened);
    return sync_fail ? -1 : 0;
}

int main(void) {
    assert(vdc_qm_visible() == 1);
    assert(vdc_qm_set_visible(1) == 0 && calls == 0);
    assert(vdc_qm_set_visible(0) == 0 && marker && vdc_qm_visible() == 0);
    assert(vdc_qm_set_visible(0) == 0 && calls == 1);
    assert(vdc_qm_set_visible(1) == 0 && !marker && vdc_qm_visible() == 1);
    write_fail = 1;
    assert(vdc_qm_set_visible(0) < 0 && marker && vdc_qm_visible() == 0);
    write_fail = 0;
    remove_fail = 1;
    assert(vdc_qm_set_visible(1) < 0 && marker);
    remove_fail = 0;
    assert(vdc_qm_set_visible(1) == 0);
    sync_fail = 1;
    assert(vdc_qm_set_visible(0) < 0 && marker && vdc_qm_visible() == 0);
    sync_fail = 0;
    read_fail = 1;
    assert(vdc_qm_visible() < 0 && vdc_qm_set_visible(1) < 0 && marker);
    read_fail = 0;
    assert(vdc_qm_set_visible(2) < 0 && marker);
    puts(
        "PASS: independent Quick Menu preference, default visible, idempotent persistence, fail closed on I/O errors");
    return 0;
}
