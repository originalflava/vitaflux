/* nl_layout.h - insert the Night Light page into Settings' Sound & Display
 * layout XML. Pure function, host-tested. */
#ifndef NL_LAYOUT_H
#define NL_LAYOUT_H
#include <stddef.h>

/* Copies xml (xml_len bytes, trailing NULs ignored) to out with fragment
 * inserted as the first child of <setting_list id="sound_settings">.
 * Returns the new length (out is NUL-terminated), or 0 to leave the
 * original untouched: not the Sound & Display page, already contains
 * our page (id_marker), or out is too small. */
size_t nl_layout_inject(const char *xml, size_t xml_len, const char *fragment, size_t frag_len,
                        const char *id_marker, char *out, size_t out_cap);
#endif
