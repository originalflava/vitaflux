/* Host test for nl_cfgio.c against an in-memory file system. */
#include <stdio.h>
#include <string.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
#include "nl_cfgio.h"

#define NF 8
static struct { char path[64]; char data[4096]; int len, used; } fs[NF];
static struct { int file, wr; } fds[8];
static int rename_overwrites = 1, short_write, delays;
static void (*on_delay)(void);

static int find(const char *p) { for (int i = 0; i < NF; i++) if (fs[i].used && !strcmp(fs[i].path, p)) return i; return -1; }
static int mk(const char *p) {
    int i = find(p);
    if (i >= 0) return i;
    for (i = 0; i < NF; i++)
        if (!fs[i].used) { fs[i].used = 1; fs[i].len = 0; strcpy(fs[i].path, p); return i; }
    return -1;
}
static void put(const char *p, const char *text) { int i = mk(p); fs[i].len = (int)strlen(text); memcpy(fs[i].data, text, fs[i].len); }
static const char *get(const char *p) { int i = find(p); if (i < 0) return NULL; fs[i].data[fs[i].len] = 0; return fs[i].data; }
static void reset(void) { memset(fs, 0, sizeof fs); rename_overwrites = 1; short_write = 0; delays = 0; on_delay = NULL; }

SceUID sceIoOpen(const char *p, int flags, SceMode m) { (void)m; int i = find(p);
    if (i < 0) { if (!(flags & SCE_O_CREAT)) return -1; i = mk(p); }
    if (flags & SCE_O_TRUNC) fs[i].len = 0;
    for (int f = 0; f < 8; f++) if (!fds[f].file) { fds[f].file = i + 1; fds[f].wr = (flags & SCE_O_WRONLY) != 0; return f + 1; }
    return -1; }
int sceIoClose(SceUID fd) { fds[fd - 1].file = 0; return 0; }
int sceIoRead(SceUID fd, void *b, SceSize n) { int i = fds[fd - 1].file - 1; int k = fs[i].len < (int)n ? fs[i].len : (int)n; memcpy(b, fs[i].data, k); return k; }
int sceIoWrite(SceUID fd, const void *b, SceSize n) { int i = fds[fd - 1].file - 1; int k = short_write ? (int)n / 2 : (int)n;
    memcpy(fs[i].data + fs[i].len, b, k); fs[i].len += k; return k; }
int sceIoRemove(const char *p) { int i = find(p); if (i < 0) return -1; fs[i].used = 0; return 0; }
int sceIoRename(const char *a, const char *b) { int i = find(a); if (i < 0) return -1; int j = find(b);
    if (j >= 0) { if (!rename_overwrites) return -1; fs[j].used = 0; }
    strcpy(fs[i].path, b); return 0; }
SceOff sceIoLseek(SceUID fd, SceOff off, int whence) { (void)off; (void)whence; return fs[fds[fd - 1].file - 1].len; }
int sceKernelDelayThread(SceUInt us) { (void)us; delays++; if (on_delay) on_delay(); return 0; }

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static char whole[NL_CFG_MAX];
static void finish_main(void) { put(NL_CFG_PATH, whole); }

int main(void) {
    nl_config c, d, e;
    reset();
    CHECK(nl_cfg_load(&c, 0, 0) == NL_CFG_NONE && c.enabled == 0 && delays == 0);

    /* save goes through the temp file, which is gone afterwards */
    nl_config_default(&c); c.enabled = 1; c.on_min = 1320; c.tone = 250;
    CHECK(nl_cfg_save(&c, 0, 0) == 0);
    CHECK(get(NL_CFG_PATH) && !get(NL_CFG_TMP_QM) && nl_config_text_complete(get(NL_CFG_PATH)));
    CHECK(nl_cfg_load(&d, 0, 0) == NL_CFG_LOADED && d.enabled == 1 && d.on_min == 1320 && d.tone == 250);
    strcpy(whole, get(NL_CFG_PATH));

    /* rename that won't replace: remove, then rename */
    rename_overwrites = 0; c.on_min = 1200;
    CHECK(nl_cfg_save(&c, 0, 0) == 0 && nl_cfg_load(&d, 0, 0) == NL_CFG_LOADED && d.on_min == 1200 && !get(NL_CFG_TMP_QM));

    /* short write: real file untouched, temp file removed */
    short_write = 1; c.on_min = 600;
    CHECK(nl_cfg_save(&c, 0, 0) < 0 && !get(NL_CFG_TMP_QM));
    short_write = 0; CHECK(nl_cfg_load(&d, 0, 0) == NL_CFG_LOADED && d.on_min == 1200);

    /* every cut-off point of a file is seen as incomplete */
    { char cut[NL_CFG_MAX]; int n = (int)strlen(whole), bad = 0;
      for (int k = 0; k < n; k++) { memcpy(cut, whole, k); cut[k] = 0; if (nl_config_text_complete(cut)) bad++; }
      CHECK(bad == 0 && nl_config_text_complete(whole)); }

    /* half-written file that stays that way: PARTIAL after a few looks */
    reset(); { char half[NL_CFG_MAX]; memcpy(half, whole, strlen(whole) / 2); half[strlen(whole) / 2] = 0; put(NL_CFG_PATH, half); }
    CHECK(nl_cfg_load(&d, 0, 0) == NL_CFG_PARTIAL && delays == 4);
    /* ... the update starts from the caller's settings, not defaults */
    nl_config_default(&e); e.enabled = 1; e.on_min = 1111; e.kelvin = 2200;
    CHECK(nl_cfg_update("kelvin", 2500, &e, &d, 0, 0) == 0 && d.on_min == 1111 && d.enabled == 1 && d.kelvin == 2500);
    CHECK(nl_cfg_load(&d, 0, 0) == NL_CFG_LOADED && d.on_min == 1111);

    /* half-written file that the other plugin finishes meanwhile: LOADED */
    reset(); put(NL_CFG_PATH, "rev=3\nenabled=1\n"); on_delay = finish_main;
    CHECK(nl_cfg_load(&d, 0, 0) == NL_CFG_LOADED && d.tone == 250 && delays == 1);

    /* between remove and rename: the other plugin's temp file has it */
    reset(); put(NL_CFG_TMP_SETTINGS, whole);
    CHECK(nl_cfg_load(&d, 0, 0) == NL_CFG_LOADED && d.tone == 250);
    reset(); put(NL_CFG_PATH, "rev=3\nena"); put(NL_CFG_TMP_SETTINGS, whole);
    CHECK(nl_cfg_load(&d, 0, 0) == NL_CFG_LOADED && d.tone == 250 && delays == 0);

    /* old builds' file on ur0: still read, saves go to ux0: */
    reset(); put(NL_CFG_LEGACY_PATH, "enabled=1\nkelvin=3000\n");
    CHECK(nl_cfg_load(&d, 0, 0) == NL_CFG_LOADED && d.enabled == 1);
    CHECK(nl_cfg_update("dim", 50, 0, &d, 0, 0) == 0 && get(NL_CFG_PATH) && d.enabled == 1 && d.dim == 50);

    /* the Settings plugin saves through its own temp file */
    reset(); nl_cfg_set_tmp(NL_CFG_TMP_SETTINGS); rename_overwrites = 0;
    put(NL_CFG_PATH, whole); put(NL_CFG_TMP_QM, "rev=3\n");           /* QM mid-save */
    CHECK(nl_cfg_update("dim", 100, 0, &d, 0, 0) == 0 && !get(NL_CFG_TMP_SETTINGS) && get(NL_CFG_TMP_QM));
    nl_cfg_set_tmp(NL_CFG_TMP_QM);

    /* log rotation */
    reset(); { char big[3000]; memset(big, 'x', sizeof big - 1); big[sizeof big - 1] = 0; put("log", big); put("log.old", "old"); }
    nl_log_rotate("log", "log.old", 4000); CHECK(get("log") && !strcmp(get("log.old"), "old"));
    nl_log_rotate("log", "log.old", 2000); CHECK(!get("log") && get("log.old") && strlen(get("log.old")) == 2999);
    nl_log_rotate("nolog", "nolog.old", 10); CHECK(!get("nolog.old"));

    printf("cfgio: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
