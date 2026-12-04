/*
 * settings.c - Night Light page in Settings > Sound & Display.
 *
 * Load it for the Settings app only:
 *     *NPXS10015
 *     ur0:tai/vitaflux_settings.suprx
 *
 * How it works (the technique HENkaku's own settings page uses; all hooks are
 * by NID, no firmware offsets):
 *  1. Watch SceSettings load/unload its core module (system_settings_core.suprx).
 *  2. When the core is loaded, hook the core's imports of sceRegMgrGetKeyInt,
 *     sceRegMgrSetKeyInt and sceRegMgrGetKeysInfo. Keys under /CONFIG/VITAFLUX
 *     are answered from ur0:data/vitaflux.cfg; everything else passes through
 *     untouched, so the real registry is never written.
 *  3. Hook SceSettings' XML layout loader and insert the Night Light page as the
 *     first entry of Sound & Display.
 * The Quick Menu plugin notices config changes within about 2 seconds.
 * No kernel calls here.
 */
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/io/fcntl.h>
#include <stddef.h>
#include <taihen.h>

#include "nl_cfgio.h"
#include "nl_core.h"
#include "nl_layout.h"
#include "settings_menu.h"

#define SETTINGS_CORE_PATH "vs0:app/NPXS10015/system_settings_core.suprx"
#define LOG_PATH "ux0:data/vitaflux_settings.log"

/* Hook slots */
enum { H_LOAD, H_UNLOAD, H_XML, H_GET, H_SET, H_INFO, H_COUNT };
static SceUID g_hook[H_COUNT] = {-1, -1, -1, -1, -1, -1};
static tai_hook_ref_t g_ref[H_COUNT];
static SceUID g_core = -1;
static int g_ready; /* registry hooks are in place */
static int g_log_lines;
static char g_xml[160 * 1024];

void *memset(void *d, int c, size_t n) { return sceClibMemset(d, c, n); }
void *memcpy(void *d, const void *s, size_t n) { return sceClibMemcpy(d, s, n); }

static void slog_line(const char *line, int n) {
    SceUID fd = sceIoOpen(LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd >= 0) {
        sceIoWrite(fd, line, (SceSize)n);
        sceIoClose(fd);
    }
}

/* Copies the value of attr="..." found in s[0..len) (first match) into out. */
static void attr_value(const char *s, int len, const char *attr, char *out, int cap) {
    int alen = (int)sceClibStrnlen(attr, 32);
    out[0] = 0;
    for (int i = 0; i + alen + 2 < len; i++) {
        if (sceClibStrncmp(s + i, attr, (SceSize)alen) == 0 && s[i + alen] == '=' &&
            (s[i + alen + 1] == '"' || s[i + alen + 1] == '\'')) {
            char q = s[i + alen + 1];
            int j = i + alen + 2, k = 0;
            while (j < len && s[j] != q && k < cap - 1) out[k++] = s[j++];
            out[k] = 0;
            return;
        }
    }
}

/* Log which Settings page a layout is, so we can see where pages can go. */
static void log_layout(const char *buf, int size, int injected) {
    if (g_log_lines++ >= 200) return;
    int head = size < 1024 ? size : 1024;
    char plugin[48], list[48], line[200];
    attr_value(buf, head, "plugin", plugin, sizeof plugin);
    int at = -1;
    for (int i = 0; i + 13 < head; i++)
        if (sceClibStrncmp(buf + i, "<setting_list", 13) == 0) { at = i; break; }
    list[0] = 0;
    if (at >= 0) attr_value(buf + at, head - at, "id", list, sizeof list);
    int n = sceClibSnprintf(line, sizeof line, "layout size=%d plugin=%s first_list=%s ready=%d injected=%d\n",
                            size, plugin[0] ? plugin : "?", list[0] ? list : "?", g_ready, injected);
    if (n > 0 && n < (int)sizeof line) slog_line(line, n);
}

static void slog(const char *what, int a, int b) {
    if (g_log_lines++ >= 200) return;
    char line[96];
    int n = sceClibSnprintf(line, sizeof line, "%s %d 0x%08X\n", what, a, b);
    if (n <= 0 || n >= (int)sizeof line) return;
    slog_line(line, n);
}

/* ---------- registry bridge ---------- */

static int ours(const char *category) {
    return category && sceClibStrcmp(category, NL_SETTINGS_CATEGORY) == 0;
}

static int snap(const int *opts, int count, int v) {
    int best = opts[0];
    for (int i = 1; i < count; i++) {
        int d = opts[i] - v, bd = best - v;
        if ((d < 0 ? -d : d) < (bd < 0 ? -bd : bd)) best = opts[i];
    }
    return best;
}
#define SNAP(arr, v) snap(arr, (int)(sizeof arr / sizeof arr[0]), v)

static int is(const char *a, const char *b) { return sceClibStrcmp(a, b) == 0; }

static int nl_reg_get(const char *name, int *value) {
    nl_config c;
    nl_cfg_load(&c, 0, 0);
    int v;
    if (!name || !value || nl_config_get(&c, name, &v) < 0) return -1;
    if (is(name, "mode")) v = SNAP(nl_opt_mode, v);
    else if (is(name, "kelvin")) v = SNAP(nl_opt_kelvin, v);
    else if (is(name, "dim")) v = SNAP(nl_opt_dim, v);
    else if (is(name, "tone")) v = SNAP(nl_opt_tone, v);
    else if (is(name, "backlight")) v = SNAP(nl_opt_backlight, v);
    else if (is(name, "on_min") || is(name, "off_min")) v = SNAP(nl_opt_time, v);
    else if (is(name, "transition_min")) v = SNAP(nl_opt_transition, v);
    *value = v;
    return 0;
}

static int reg_get_int(const char *category, const char *name, int *value) {
    if (ours(category)) return nl_reg_get(name, value);
    return TAI_CONTINUE(int, g_ref[H_GET], category, name, value);
}

static int reg_set_int(const char *category, const char *name, int value) {
    if (ours(category)) {
        int r = nl_cfg_update(name, value, 0, 0, 0);
        slog(name ? name : "?", value, r);
        return r < 0 ? -1 : 0;
    }
    return TAI_CONTINUE(int, g_ref[H_SET], category, name, value);
}

/* sceRegMgrGetKeysInfo: Settings asks what type each key is. Ours are ints. */
typedef struct {
    int size;
    const char *name;
    int type;
    int unk;
} reg_keys_info;

static int reg_keys_info_hook(const char *category, reg_keys_info *info, int unk) {
    if (ours(category)) {
        if (!info) return -1;
        info->type = 0x00040000; /* integer */
        return 0;
    }
    return TAI_CONTINUE(int, g_ref[H_INFO], category, info, unk);
}

/* ---------- layout ---------- */

static int xml_load_hook(int ctx, void *buf, int size, int unk) {
    if (buf && size > 0 && buf != g_xml) {
        size_t n = 0;
        if (g_ready)
            n = nl_layout_inject((const char *)buf, (size_t)size, nl_settings_fragment,
                                 sizeof nl_settings_fragment - 1, NL_SETTINGS_LIST_ID, g_xml,
                                 sizeof g_xml);
        log_layout((const char *)buf, size, n != 0);
        if (n) {
            buf = g_xml;
            size = (int)n;
        }
    }
    return TAI_CONTINUE(int, g_ref[H_XML], ctx, buf, size, unk);
}

/* ---------- attach to the settings core ---------- */

static void release(int i) {
    if (g_hook[i] >= 0) {
        taiHookRelease(g_hook[i], g_ref[i]);
        g_hook[i] = -1;
    }
}

static void detach(void) {
    g_ready = 0;
    release(H_INFO);
    release(H_SET);
    release(H_GET);
    g_core = -1;
}

/* SceSettings' import of the PAF layout loader is only resolved once PAF is
 * loaded (taiHEN returns STUB_NOT_RESOLVED before that), so keep trying. */
static void try_xml_hook(const char *when) {
    if (g_hook[H_XML] >= 0) return;
    g_hook[H_XML] = taiHookFunctionImport(&g_ref[H_XML], "SceSettings", 0x3D643CE8, 0x19FE55A8,
                                          xml_load_hook);
    slog(when, 0, g_hook[H_XML]);
}

static void attach(SceUID core) {
    if (g_ready && core == g_core) return;
    detach();
    g_core = core;
    /* SceRegMgr user library (0xC436F916) as imported by the settings core. */
    g_hook[H_GET] = taiHookFunctionImport(&g_ref[H_GET], "SceSystemSettingsCore", 0xC436F916,
                                          0x16DDF3DC, reg_get_int);
    g_hook[H_SET] = taiHookFunctionImport(&g_ref[H_SET], "SceSystemSettingsCore", 0xC436F916,
                                          0xD72EA399, reg_set_int);
    g_hook[H_INFO] = taiHookFunctionImport(&g_ref[H_INFO], "SceSystemSettingsCore", 0xC436F916,
                                           0x58421DD1, reg_keys_info_hook);
    slog("attach_get", core, g_hook[H_GET]);
    slog("attach_set", core, g_hook[H_SET]);
    slog("attach_info", core, g_hook[H_INFO]);
    try_xml_hook("xml_hook_at_attach");
    if (g_hook[H_GET] < 0 || g_hook[H_SET] < 0 || g_hook[H_INFO] < 0) {
        detach(); /* fail closed: no page without working keys */
        return;
    }
    g_ready = 1;
}

static void log_path(const char *what, const char *path, int r) {
    if (g_log_lines++ >= 200) return;
    char line[200];
    int n = sceClibSnprintf(line, sizeof line, "%s %s -> 0x%08X\n", what, path ? path : "(null)", r);
    if (n > 0 && n < (int)sizeof line) slog_line(line, n);
}

static SceUID load_start_hook(char *path, SceSize args, void *argp, int flags, void *opt, int *status) {
    SceUID r = TAI_CONTINUE(SceUID, g_ref[H_LOAD], path, args, argp, flags, opt, status);
    log_path("load", path, r);
    if (r >= 0) try_xml_hook("xml_hook_after_load");
    if (r >= 0 && path && sceClibStrcmp(path, SETTINGS_CORE_PATH) == 0) attach(r);
    return r;
}

static int stop_unload_hook(SceUID modid, SceSize args, void *argp, int flags, void *opt, int *status) {
    if (modid == g_core) detach();
    return TAI_CONTINUE(int, g_ref[H_UNLOAD], modid, args, argp, flags, opt, status);
}

/* ---------- module ---------- */

int module_start(SceSize argc, const void *args);
int _start(SceSize argc, const void *args) __attribute__((weak, alias("module_start")));

int module_start(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    /* SceSettings' imports of sceKernelLoadStartModule / sceKernelStopUnloadModule
     * (SceLibKernel 0xCAE9ACE6) and of the PAF XML layout loader (0x3D643CE8). */
    g_hook[H_LOAD] = taiHookFunctionImport(&g_ref[H_LOAD], "SceSettings", 0xCAE9ACE6, 0x2DCC4AFA,
                                           load_start_hook);
    g_hook[H_UNLOAD] = taiHookFunctionImport(&g_ref[H_UNLOAD], "SceSettings", 0xCAE9ACE6, 0x2415F8A4,
                                             stop_unload_hook);
    slog("start_load_hook", 0, g_hook[H_LOAD]);
    slog("start_unload_hook", 0, g_hook[H_UNLOAD]);
    try_xml_hook("xml_hook_at_start"); /* usually not resolved yet: retried later */
    /* Keep running even if some hooks failed, so the log shows what works. */
    /* The core may already be loaded if we were started late. */
    tai_module_info_t info;
    sceClibMemset(&info, 0, sizeof info);
    info.size = sizeof info;
    int r = taiGetModuleInfo("SceSystemSettingsCore", &info);
    slog("core_already_loaded", info.modid, r);
    if (r >= 0) attach(info.modid);
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    detach();
    release(H_XML);
    release(H_UNLOAD);
    release(H_LOAD);
    return SCE_KERNEL_STOP_SUCCESS;
}
