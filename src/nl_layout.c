/* nl_layout.c - see nl_layout.h */
#include "nl_layout.h"

/* Index of needle in hay[from, to), or (size_t)-1. */
static size_t find(const char *hay, size_t from, size_t to, const char *needle) {
    size_t n = 0;
    while (needle[n]) n++;
    if (!n || to < n) return (size_t)-1;
    for (size_t i = from; i + n <= to; i++) {
        size_t j = 0;
        while (j < n && hay[i + j] == needle[j]) j++;
        if (j == n) return i;
    }
    return (size_t)-1;
}

/* Index of the '>' closing the tag that starts at 'start' (quotes respected). */
static size_t close_of(const char *s, size_t start, size_t len) {
    char q = 0;
    for (size_t i = start; i < len; i++) {
        char ch = s[i];
        if (q) {
            if (ch == q) q = 0;
        } else if (ch == '"' || ch == '\'') {
            q = ch;
        } else if (ch == '>') {
            return i;
        }
    }
    return (size_t)-1;
}

static int tag_has(const char *s, size_t start, size_t end, const char *attr, const char *value) {
    /* attr="value" or attr='value' */
    char a[64], b[64];
    size_t i = 0, k = 0;
    while (attr[k] && i < sizeof a - 4) a[i] = b[i] = attr[k], i++, k++;
    a[i] = b[i] = '=';
    a[i + 1] = '"';
    b[i + 1] = '\'';
    i += 2;
    k = 0;
    while (value[k] && i < sizeof a - 2) a[i] = b[i] = value[k], i++, k++;
    a[i] = '"';
    b[i] = '\'';
    a[i + 1] = b[i + 1] = 0;
    return find(s, start, end, a) != (size_t)-1 || find(s, start, end, b) != (size_t)-1;
}

size_t nl_layout_inject(const char *xml, size_t len, const char *frag, size_t flen,
                        const char *id_marker, char *out, size_t cap) {
    if (!xml || !frag || !out || !len || !flen) return 0;
    while (len && xml[len - 1] == 0) len--;
    if (len + flen + 1 > cap) return 0;

    /* Root element must be the Sound & Display page, near the top. */
    size_t root = find(xml, 0, len < 512 ? len : 512, "<system_settings");
    if (root == (size_t)-1) return 0;
    size_t root_end = close_of(xml, root, len);
    if (root_end == (size_t)-1) return 0;
    if (!tag_has(xml, root, root_end, "plugin", "sound_settings_plugin")) return 0;

    /* Don't inject twice (e.g. the page is reloaded from our own buffer). */
    if (tag_has(xml, 0, len, "id", id_marker)) return 0;

    /* First <setting_list ...> after the root must be id="sound_settings". */
    size_t list = find(xml, root_end, len, "<setting_list");
    if (list == (size_t)-1) return 0;
    size_t list_end = close_of(xml, list, len);
    if (list_end == (size_t)-1 || xml[list_end - 1] == '/') return 0;
    if (!tag_has(xml, list, list_end, "id", "sound_settings")) return 0;

    size_t at = list_end + 1, o = 0;
    for (size_t i = 0; i < at; i++) out[o++] = xml[i];
    for (size_t i = 0; i < flen; i++) out[o++] = frag[i];
    for (size_t i = at; i < len; i++) out[o++] = xml[i];
    out[o] = 0;
    return o;
}
