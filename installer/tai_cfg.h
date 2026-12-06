/* taiHEN config.txt editing for the vitaflux installer. Pure C, no Vita
 * calls, so it is tested on the host (tests/installer_host_test.c). */
#ifndef TAI_CFG_H
#define TAI_CFG_H

#include <stddef.h>

#define TC_KERNEL_LINE "ur0:tai/vitaflux.skprx"
#define TC_SETTINGS_LINE "ur0:tai/vitaflux_settings.suprx"

typedef struct {
    int kernel_ok;      /* TC_KERNEL_LINE active under *KERNEL */
    int settings_ok;    /* TC_SETTINGS_LINE active under *NPXS10015 */
    int stray;          /* other active lines naming vitaflux (wrong path or section) */
    int qmr;            /* QuickMenuReborn listed (active line) */
    int qmr_section_ok; /* ...and under *main */
    int conflicts;      /* VitaBright / VitaDisplayCalibration listed */
    int kernel_sections, npxs_sections; /* how many of each header */
} tc_status;

void tc_check(const char *cfg, size_t len, tc_status *st);

/* Rebuilds the config: every active line naming vitaflux is removed, then
 * (if install) TC_KERNEL_LINE goes at the end of the first *KERNEL section
 * and TC_SETTINGS_LINE at the end of the first *NPXS10015 section; missing
 * sections are added at the end. Everything else is kept byte for byte,
 * line endings included. Returns the new length, or -1 if out is too small. */
int tc_rewrite(const char *cfg, size_t len, int install, char *out, size_t out_size);

#endif
