#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <psp2/system_param.h>
#include "menu_locale.h"

int main(void) {
    size_t n, len;
    const char *en = vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_ENGLISH_US, &n);
    assert(n == strlen(en));
    assert(strstr(en, "Display calibration"));
    assert(vdc_menu_fragment(-1, &len) == en && len == n);
    assert(vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_ENGLISH_GB, &len) == en && len == n);
    assert(vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_JAPANESE, &len) == en && len == n);
    const char *it = vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_ITALIAN, &len);
    assert(it != en && strlen(it) == len && strstr(it, "Calibrazione schermo"));
    const char *fr = vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_FRENCH, &len);
    assert(fr != en && strlen(fr) == len && strstr(fr, "Calibrage"));
    const char *es = vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_SPANISH, &len);
    assert(es != en && strlen(es) == len && strstr(es, "Calibraci"));
    const char *de = vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_GERMAN, &len);
    assert(de != en && strlen(de) == len && strstr(de, "Bildschirmkalibrierung"));
    const char *pt = vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_PORTUGUESE_PT, &len);
    assert(pt != en && strlen(pt) == len && strstr(pt, "Calibra"));
    assert(vdc_menu_fragment(SCE_SYSTEM_PARAM_LANG_PORTUGUESE_BR, &len) == pt && strlen(pt) == len);
    puts("PASS: SDK language IDs, English fallback, immutable UTF-8 fragments and correct lengths");
    return 0;
}
