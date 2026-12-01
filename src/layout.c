#include "layout.h"

static size_t find(const char *s, size_t n, const char *needle, size_t m, size_t from) {
    if (m > n || from > n - m)
        return n;
    for (size_t i = from; i <= n - m; i++) {
        size_t j = 0;
        while (j < m && s[i + j] == needle[j])
            j++;
        if (j == m)
            return i;
    }
    return n;
}

#define FIND(s, n, lit, from) find(s, n, lit, sizeof(lit) - 1, from)

static void copy(char *d, const char *s, size_t n) {
    for (size_t i = 0; i < n; i++)
        d[i] = s[i];
}

static size_t tag_end(const char *s, size_t n, size_t from) {
    char quote = 0;
    for (size_t i = from; i < n; i++) {
        if (quote) {
            if (s[i] == quote)
                quote = 0;
        } else if (s[i] == '"' || s[i] == '\'')
            quote = s[i];
        else if (s[i] == '>')
            return i;
    }
    return n;
}

size_t vdc_inject_layout(const char *input, size_t n, const char *fragment, size_t f, char *out,
                         size_t cap) {
    if (!input || !fragment || !out || !n || !f || n > cap || f >= cap - n)
        return 0;
    while (n && input[n - 1] == 0)
        n--;
    size_t root = FIND(input, n, "<system_settings", 0);
    if (root >= n || root > 256)
        return 0;
    size_t end = tag_end(input, n, root);
    if (end >= n)
        return 0;
    if (FIND(input, end, "plugin=\"sound_settings_plugin\"", root) == end &&
        FIND(input, end, "plugin='sound_settings_plugin'", root) == end)
        return 0;
    if (FIND(input, n, "id=\"vdc_calibration\"", 0) != n)
        return 0;
    size_t list = FIND(input, n, "<setting_list", end + 1);
    if (list >= n)
        return 0;
    end = tag_end(input, n, list);
    if (end >= n || input[end - 1] == '/')
        return 0;
    if (FIND(input, end, "id=\"sound_settings\"", list) == end &&
        FIND(input, end, "id='sound_settings'", list) == end)
        return 0;
    size_t pos = end + 1;
    copy(out, input, pos);
    copy(out + pos, fragment, f);
    copy(out + pos + f, input + pos, n - pos);
    out[n + f] = 0;
    return n + f;
}
