/* vitaflux installer: puts every file where taiHEN and QuickMenuReborn really
 * look for it, adds the config.txt lines, and checks the whole setup.
 *
 *   X        install / update
 *   Triangle uninstall
 *   Circle   exit
 *
 * The check report is also saved to ux0:data/vitaflux_install.txt. */
#include <psp2/ctrl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "debugscreen/debugScreen.h"
#include "tai_cfg.h"

#ifndef VF_VERSION
#define VF_VERSION "?"
#endif

#define CFG_UX0 "ux0:tai/config.txt"
#define CFG_UR0 "ur0:tai/config.txt"
#define QMR_UX0 "ux0:QuickMenuReborn/"
#define QMR_UR0 "ur0:QuickMenuReborn/"
#define REPORT_PATH "ux0:data/vitaflux_install.txt"
#define LOG_PATH "ux0:data/vitaflux.log"

#define COL_TEXT 0xDDDDDD
#define COL_DIM 0x888888
#define COL_OK 0x55DD55
#define COL_BAD 0xFF5555
#define COL_WARN 0xFFCC44
#define COL_HEAD 0xFFAA55

/* ---------- output: screen + report ---------- */

static char g_report[16 * 1024];
static int g_report_len;

static void out(unsigned col, const char *fmt, ...) {
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    psvDebugScreenSetFgColor(col);
    psvDebugScreenPuts(line);
    int n = (int)strlen(line);
    if (g_report_len + n < (int)sizeof g_report) {
        memcpy(g_report + g_report_len, line, n);
        g_report_len += n;
    }
}

static void clear_screen(void) {
    psvDebugScreenClear(0x101010);
    g_report_len = 0;
}

static void save_report(void) {
    sceIoMkdir("ux0:data", 0777);
    SceUID fd = sceIoOpen(REPORT_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return;
    sceIoWrite(fd, g_report, g_report_len);
    sceIoClose(fd);
}

/* ---------- files ---------- */

static int exists(const char *path) {
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0;
}

static long file_size(const char *path) {
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0 ? (long)st.st_size : -1;
}

static int read_all(const char *path, char *buf, int size) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return fd;
    int n = sceIoRead(fd, buf, size);
    sceIoClose(fd);
    return n;
}

static int write_all(const char *path, const char *buf, int len) {
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return fd;
    int n = sceIoWrite(fd, buf, len);
    sceIoClose(fd);
    return n == len ? 0 : (n < 0 ? n : -1);
}

static char g_copy_buf[256 * 1024];

static int copy_file(const char *src, const char *dst) {
    int n = read_all(src, g_copy_buf, sizeof g_copy_buf);
    if (n <= 0) return n < 0 ? n : -1;
    if (n == (int)sizeof g_copy_buf) return -2; /* too big: should never happen */
    char tmp[128];
    snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    int r = write_all(tmp, g_copy_buf, n);
    if (r < 0) {
        sceIoRemove(tmp);
        return r;
    }
    sceIoRemove(dst);
    r = sceIoRename(tmp, dst);
    if (r < 0) {
        sceIoRemove(tmp);
        return r;
    }
    return file_size(dst) == n ? 0 : -3;
}

/* Same files: compares sizes and contents. */
static int same_file(const char *a, const char *b) {
    static char bb[256 * 1024];
    int na = read_all(a, g_copy_buf, sizeof g_copy_buf);
    int nb = read_all(b, bb, sizeof bb);
    return na > 0 && na == nb && memcmp(g_copy_buf, bb, na) == 0;
}

/* ---------- the setup ---------- */

static const char *cfg_path(void) { return exists(CFG_UX0) ? CFG_UX0 : CFG_UR0; }

/* QuickMenuReborn 2.5 loads plugins from ux0:QuickMenuReborn/ if that folder
 * exists, and only otherwise from ur0:QuickMenuReborn/. */
static const char *qmr_dir(void) { return exists(QMR_UX0) ? QMR_UX0 : QMR_UR0; }

static const char *other_qmr_dir(void) { return exists(QMR_UX0) ? QMR_UR0 : QMR_UX0; }

static char g_cfg[64 * 1024], g_cfg_new[64 * 1024 + 256];

static int check(void) {
    int problems = 0;
    char p[128];

    out(COL_HEAD, "vitaflux %s - setup check\n\n", VF_VERSION);

    const char *cfg = cfg_path();
    int n = read_all(cfg, g_cfg, sizeof g_cfg - 1);
    out(COL_TEXT, "taiHEN config: %s\n", cfg);
    if (exists(CFG_UX0) && exists(CFG_UR0))
        out(COL_DIM, "  (ux0:tai/config.txt exists, so ur0:tai/config.txt is ignored)\n");
    tc_status st;
    memset(&st, 0, sizeof st);
    if (n < 0) {
        out(COL_BAD, "  cannot read it (0x%08X)\n", n);
        problems++;
    } else {
        tc_check(g_cfg, n, &st);
    }

    out(st.kernel_ok ? COL_OK : COL_BAD, "  %s *KERNEL  ur0:tai/vitaflux.skprx\n", st.kernel_ok ? "[ok]" : "[--]");
    out(st.settings_ok ? COL_OK : COL_BAD, "  %s *NPXS10015  ur0:tai/vitaflux_settings.suprx\n", st.settings_ok ? "[ok]" : "[--]");
    problems += !st.kernel_ok + !st.settings_ok;
    if (st.stray) {
        out(COL_BAD, "  [!!] %d other vitaflux line(s) in the wrong place\n", st.stray);
        problems++;
    }
    if (st.kernel_sections > 1 || st.npxs_sections > 1)
        out(COL_WARN, "  [!] *KERNEL or *NPXS10015 appears more than once\n");

    out(st.qmr ? COL_OK : COL_BAD, "  %s QuickMenuReborn listed%s\n", st.qmr ? "[ok]" : "[--]",
        st.qmr && !st.qmr_section_ok ? " (not under *main!)" : "");
    if (!st.qmr) {
        out(COL_BAD, "       Install QuickMenuReborn V2.5 first (Quick Menu part)\n");
        problems++;
    } else if (!st.qmr_section_ok) {
        problems++;
    }
    if (st.conflicts) out(COL_WARN, "  [!] VitaBright / VitaDisplayCalibration also listed: they fight\n       over the screen colours\n");

    out(COL_TEXT, "\nFiles:\n");
    static const char *const tai_files[2] = {"ur0:tai/vitaflux.skprx", "ur0:tai/vitaflux_settings.suprx"};
    for (int i = 0; i < 2; i++) {
        int e = exists(tai_files[i]);
        out(e ? COL_OK : COL_BAD, "  %s %s\n", e ? "[ok]" : "[--]", tai_files[i]);
        problems += !e;
    }
    const char *qd = qmr_dir();
    snprintf(p, sizeof p, "%svitaflux.suprx", qd);
    int e = exists(p);
    out(e ? COL_OK : COL_BAD, "  %s %s\n", e ? "[ok]" : "[--]", p);
    problems += !e;
    out(COL_DIM, "       QuickMenuReborn reads %s%s\n", qd,
        strcmp(qd, QMR_UX0) == 0 ? " (it exists, so the ur0 one is ignored)" : "");

    static const char *const strays[4] = {"ur0:tai/vitaflux.suprx", "ux0:tai/vitaflux.suprx", "ux0:tai/vitaflux.skprx",
                                          "ux0:tai/vitaflux_settings.suprx"};
    for (int i = 0; i < 4; i++)
        if (exists(strays[i])) out(COL_WARN, "  [!] stray copy %s\n", strays[i]);
    snprintf(p, sizeof p, "%svitaflux.suprx", other_qmr_dir());
    if (exists(p)) out(COL_DIM, "       unused copy %s\n", p);

    out(COL_TEXT, "\nLast run:\n");
    long ls = file_size(LOG_PATH);
    if (ls > 0) {
        out(COL_OK, "  [ok] Quick Menu part has run (%s, %ld bytes)\n", LOG_PATH, ls);
    } else {
        out(COL_DIM, "  no %s yet: open the Quick Menu once after reboot\n", LOG_PATH);
    }

    out(problems ? COL_BAD : COL_OK, "\n%s\n", problems ? "Not set up correctly." : "Everything is in place.");
    return problems;
}

static int set_up(int install) {
    char p[128], src[128];
    int errors = 0;
    out(COL_HEAD, install ? "Installing vitaflux %s\n\n" : "Removing vitaflux %s\n\n", VF_VERSION);

    /* 1. files */
    static const char *const names[3] = {"vitaflux.skprx", "vitaflux_settings.suprx", "vitaflux.suprx"};
    const char *qd = qmr_dir();
    for (int i = 0; i < 3; i++) {
        const char *dir = i < 2 ? "ur0:tai/" : qd;
        snprintf(p, sizeof p, "%s%s", dir, names[i]);
        if (install) {
            if (i == 2) sceIoMkdir(qd, 0777);
            snprintf(src, sizeof src, "app0:payload/%s", names[i]);
            int r = exists(p) && same_file(src, p) ? 0 : copy_file(src, p);
            out(r < 0 ? COL_BAD : COL_OK, "  %s %s", r < 0 ? "[!!]" : "[ok]", p);
            if (r < 0) out(COL_BAD, " (error 0x%08X)", r);
            out(COL_TEXT, "\n");
            errors += r < 0;
        } else if (exists(p)) {
            int r = sceIoRemove(p);
            out(r < 0 ? COL_BAD : COL_OK, "  %s removed %s\n", r < 0 ? "[!!]" : "[ok]", p);
        }
    }
    /* copies in places nothing loads them from */
    static const char *const strays[4] = {"ur0:tai/vitaflux.suprx", "ux0:tai/vitaflux.suprx", "ux0:tai/vitaflux.skprx",
                                          "ux0:tai/vitaflux_settings.suprx"};
    for (int i = 0; i < 4; i++)
        if (exists(strays[i]) && sceIoRemove(strays[i]) >= 0) out(COL_OK, "  [ok] removed stray %s\n", strays[i]);
    snprintf(p, sizeof p, "%svitaflux.suprx", other_qmr_dir());
    if (exists(p) && sceIoRemove(p) >= 0) out(COL_OK, "  [ok] removed unused %s\n", p);

    /* 2. config.txt */
    const char *cfg = cfg_path();
    int n = read_all(cfg, g_cfg, sizeof g_cfg);
    if (n < 0 || n == (int)sizeof g_cfg) {
        out(COL_BAD, "  [!!] cannot read %s (0x%08X): config not changed\n", cfg, n);
        return errors + 1;
    }
    int m = tc_rewrite(g_cfg, n, install, g_cfg_new, sizeof g_cfg_new);
    if (m < 0) {
        out(COL_BAD, "  [!!] config too large: not changed\n");
        return errors + 1;
    }
    if (m == n && memcmp(g_cfg, g_cfg_new, n) == 0) {
        out(COL_OK, "  [ok] %s already correct\n", cfg);
    } else {
        /* first backup is kept: it's the user's config from before vitaflux */
        snprintf(p, sizeof p, "%s.vitaflux-backup", cfg);
        if (!exists(p)) write_all(p, g_cfg, n);
        snprintf(src, sizeof src, "%s.tmp", cfg);
        int r = write_all(src, g_cfg_new, m);
        if (r >= 0) {
            sceIoRemove(cfg);
            r = sceIoRename(src, cfg);
            if (r < 0) r = write_all(cfg, g_cfg_new, m); /* rename refused: write in place */
        }
        /* verify */
        static char verify[sizeof g_cfg_new];
        int v = read_all(cfg, verify, sizeof verify);
        if (r < 0 || v != m || memcmp(verify, g_cfg_new, m) != 0) {
            out(COL_BAD, "  [!!] writing %s failed (0x%08X): restoring the backup\n", cfg, r);
            write_all(cfg, g_cfg, n);
            return errors + 1;
        }
        out(COL_OK, "  [ok] %s updated (backup: %s)\n", cfg, p);
        sceIoRemove(src);
    }
    return errors;
}

/* ---------- main ---------- */

static unsigned wait_button(void) {
    SceCtrlData pad, old;
    sceCtrlPeekBufferPositive(0, &old, 1);
    for (;;) {
        sceCtrlPeekBufferPositive(0, &pad, 1);
        unsigned pressed = pad.buttons & ~old.buttons;
        old = pad;
        if (pressed & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_TRIANGLE)) return pressed;
        sceKernelDelayThread(16 * 1000);
    }
}

static void footer(const char *text) {
    out(COL_DIM, "\n%s\n", text);
}

int main(void) {
    psvDebugScreenInit();
    psvDebugScreenSetFont(psvDebugScreenScaleFont2x(psvDebugScreenGetFont()));

    for (;;) {
        clear_screen();
        check();
        save_report();
        footer("X install/update   Triangle uninstall   Circle exit\n(report saved to " REPORT_PATH ")");
        unsigned b = wait_button();
        if (b & SCE_CTRL_CIRCLE) break;

        int install = (b & SCE_CTRL_CROSS) != 0;
        clear_screen();
        int errors = set_up(install);
        out(errors ? COL_BAD : COL_OK, "\n%s\n", errors ? "Finished with errors (see above)." : "Done.");
        save_report();
        footer(errors ? "X back to the check   Circle exit"
                      : "X reboot now (needed for the change to apply)   Circle back");
        b = wait_button();
        if (!errors && (b & SCE_CTRL_CROSS)) {
            scePowerRequestColdReset();
            sceKernelDelayThread(10 * 1000 * 1000);
        }
        if (errors && (b & SCE_CTRL_CIRCLE)) break;
    }
    sceKernelExitProcess(0);
    return 0;
}
