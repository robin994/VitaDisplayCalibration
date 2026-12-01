#ifndef VDC_MENU_LOCALE_H
#define VDC_MENU_LOCALE_H
#include <stddef.h>
/* Embedded immutable UTF-8 XML; length excludes terminating NUL. Unknown
 * language IDs (including a failed registry read) select English. */
const char *vdc_menu_fragment(int language, size_t *size);
#endif
