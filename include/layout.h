#ifndef VDC_LAYOUT_H
#define VDC_LAYOUT_H
#include <stddef.h>
/* Return length excluding NUL, or 0 if the original should pass through unchanged. */
size_t vdc_inject_layout(const char *input, size_t input_size, const char *fragment,
                         size_t fragment_size, char *out, size_t out_size);
#endif
