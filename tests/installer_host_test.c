/* Host tests for the installer's config.txt editing. */
#include <stdio.h>
#include <string.h>

#include "../installer/tai_cfg.h"

static int fails;

static void expect_rewrite(const char *name, const char *in, int install, const char *want) {
    char out[4096];
    int n = tc_rewrite(in, strlen(in), install, out, sizeof out);
    if (n < 0 || (size_t)n != strlen(want) || memcmp(out, want, n) != 0) {
        fails++;
        printf("FAIL %s\n--- got ---\n%.*s\n--- want ---\n%s\n", name, n < 0 ? 0 : n, out, want);
    }
    /* idempotent, and check agrees */
    char again[4096];
    int m = tc_rewrite(out, n, install, again, sizeof again);
    if (m != n || memcmp(again, out, n) != 0) {
        fails++;
        printf("FAIL %s: not idempotent\n", name);
    }
    tc_status st;
    tc_check(out, n, &st);
    if (st.kernel_ok != install || st.settings_ok != install || st.stray) {
        fails++;
        printf("FAIL %s: check after rewrite k=%d s=%d stray=%d\n", name, st.kernel_ok, st.settings_ok, st.stray);
    }
}

int main(void) {
    expect_rewrite("typical",
                   "# taiHEN config\n*KERNEL\nur0:tai/yamt.skprx\n\n*main\nur0:tai/QuickMenuReborn.suprx\n*NPXS10015\nur0:tai/other.suprx\n",
                   1,
                   "# taiHEN config\n*KERNEL\nur0:tai/yamt.skprx\nur0:tai/vitaflux.skprx\n\n*main\nur0:tai/QuickMenuReborn.suprx\n*NPXS10015\nur0:tai/other.suprx\nur0:tai/vitaflux_settings.suprx\n");

    expect_rewrite("crlf, no npxs, no final newline",
                   "*KERNEL\r\nur0:tai/a.skprx\r\n*main\r\nur0:tai/b.suprx",
                   1,
                   "*KERNEL\r\nur0:tai/a.skprx\r\nur0:tai/vitaflux.skprx\r\n*main\r\nur0:tai/b.suprx\r\n*NPXS10015\r\nur0:tai/vitaflux_settings.suprx\r\n");

    expect_rewrite("wrong entries removed",
                   "*KERNEL\nur0:tai/vitaflux.skprx\n*main\nur0:QuickMenuReborn/vitaflux.suprx\nux0:tai/VitaFlux_settings.suprx\n*NPXS10015\n# ur0:tai/vitaflux_settings.suprx (comment kept)\n",
                   1,
                   "*KERNEL\nur0:tai/vitaflux.skprx\n*main\n*NPXS10015\nur0:tai/vitaflux_settings.suprx\n# ur0:tai/vitaflux_settings.suprx (comment kept)\n");

    expect_rewrite("uninstall",
                   "*KERNEL\nur0:tai/vitaflux.skprx\nur0:tai/a.skprx\n*NPXS10015\nur0:tai/vitaflux_settings.suprx\n",
                   0,
                   "*KERNEL\nur0:tai/a.skprx\n*NPXS10015\n");

    expect_rewrite("empty file", "", 1, "*KERNEL\nur0:tai/vitaflux.skprx\n*NPXS10015\nur0:tai/vitaflux_settings.suprx\n");

    expect_rewrite("trailing comment block stays after our line",
                   "*KERNEL\nur0:tai/a.skprx\n\n# disabled:\n# ur0:tai/b.skprx\n\n*main\nx\n",
                   1,
                   "*KERNEL\nur0:tai/a.skprx\nur0:tai/vitaflux.skprx\n\n# disabled:\n# ur0:tai/b.skprx\n\n*main\nx\n*NPXS10015\nur0:tai/vitaflux_settings.suprx\n");

    {
        const char *c = "*KERNEL\nur0:tai/vitaflux.skprx\n*main\nur0:tai/QuickMenuReborn.suprx\nur0:tai/VitaBrightEX.suprx\n*KERNEL\n";
        tc_status st;
        tc_check(c, strlen(c), &st);
        if (!st.kernel_ok || st.settings_ok || !st.qmr || !st.qmr_section_ok || st.conflicts != 1 || st.kernel_sections != 2) {
            fails++;
            printf("FAIL check flags\n");
        }
    }
    {
        char small[10];
        if (tc_rewrite("*KERNEL\n", 8, 1, small, sizeof small) != -1) {
            fails++;
            printf("FAIL overflow not reported\n");
        }
    }
    printf(fails ? "installer tests: %d FAILED\n" : "installer tests: all passed\n", fails);
    return fails != 0;
}
