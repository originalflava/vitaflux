/*
 * vitaflux.c - vitaflux Quick Menu plugin (QuickMenuReborn V2.5 frontend).
 *
 *   ---------------------------------------------------------------
 *   vitaflux: On                                           [x]
 *   [====================o---------------------------------------]
 *   Intensity  3400 K, dims 25%
 *
 * Install as ur0:QuickMenuReborn/vitaflux.suprx (loaded by QuickMenuReborn,
 * NOT listed in tai/config.txt). Needs vitaflux.skprx under *KERNEL, which
 * owns the display's colour matrix. This plugin decides what colour the screen
 * should be (switch, slider, 24/7 or schedule, dimming) and sends per-channel
 * gains to the kernel plugin. Mode and schedule are set in Settings
 * (vitaflux_settings.suprx); both plugins share ur0:data/vitaflux.cfg.
 *
 * Threads: Quick Menu callbacks only edit the config and signal. One worker
 * thread makes every kernel call (fades, schedule, re-send) and polls the
 * config file for changes made in Settings.
 */
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/rtc.h>
#include <stdarg.h>
#include <stddef.h>

#include <quickmenureborn/qm_reborn.h>

#include "nl_cfgio.h"
#include "nl_core.h"
#include "vitaflux_kernel.h"

#define LOG_PATH "ux0:data/vitaflux.log"
#define PENDING_PATH "ux0:data/vitaflux.pending"

#define SEP_ID "vitaflux_sep"
#define ROW_ID "vitaflux_row"
#define TITLE_ID "vitaflux_title"
#define CHECK_ID "vitaflux_check"
#define SLIDER_ID "vitaflux_slider"
#define DETAIL_ID "vitaflux_detail"
#define TONE_SLIDER_ID "vitaflux_tone"
#define TONE_LABEL_ID "vitaflux_tone_label"

/* Native QuickMenuReborn V2.5 separator style. */
#define SEPARATOR_STYLE 0x26C7781E

#define LOADED_TITLE 1u
#define LOADED_SLIDER 2u
#define LOADED_DETAIL 4u
#define LOADED_TONE 8u

#define FADE_TICK_US 16000
#define POLL_US 2000000
#define LOG_MAX_LINES 400

/* ---------- state ---------- */

static nl_config g_cfg;              /* guarded by g_mutex (with the cfg file) */
static char g_cfg_text[NL_CFG_MAX];  /* last text read/written, for change detection */
static volatile unsigned g_req;      /* bumped on every user change */
static volatile int g_stop;
static SceUID g_mutex = -1, g_sema = -1, g_thread = -1;
static volatile int g_now_k;         /* temperature on screen, for the label */
static volatile unsigned g_loaded;   /* which widgets are on screen */
static float g_slider_scale = 100.0f; /* PAF progressbar default max */
static int g_scale_probed;
static int g_log_lines;
static const char *g_widgets[8]; /* registered so far, in order */
static int g_created;

/* -nostdlib: the compiler may still emit these for struct copies. */
void *memset(void *d, int c, size_t n) { return sceClibMemset(d, c, n); }
void *memcpy(void *d, const void *s, size_t n) { return sceClibMemcpy(d, s, n); }

/* ---------- helpers ---------- */

static void nl_log(const char *fmt, ...) {
    if (g_log_lines >= LOG_MAX_LINES) return;
    g_log_lines++;
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    int n = sceClibVsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
    SceUID fd = sceIoOpen(LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd < 0) return;
    sceIoWrite(fd, buf, (SceSize)n);
    sceIoClose(fd);
}

static int64_t now_us(void) { return (int64_t)sceKernelGetProcessTimeWide(); }
static void lock(void) { if (g_mutex >= 0) sceKernelLockMutex(g_mutex, 1, NULL); }
static void unlock(void) { if (g_mutex >= 0) sceKernelUnlockMutex(g_mutex, 1); }

static nl_config cfg_snapshot(void) {
    nl_config c;
    lock();
    c = g_cfg;
    unlock();
    return c;
}

static int file_exists(const char *path) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return 0;
    sceIoClose(fd);
    return 1;
}

static void write_text(const char *path, const char *text) {
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return;
    if (text) sceIoWrite(fd, text, (SceSize)sceClibStrnlen(text, 512));
    sceIoClose(fd);
}

static int read_text(const char *path, char *buf, int size) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return fd;
    int n = sceIoRead(fd, buf, (SceSize)(size - 1));
    sceIoClose(fd);
    buf[n > 0 ? n : 0] = 0;
    return n;
}

static int sec_of_day(void) {
    SceDateTime t;
    if (sceRtcGetCurrentClockLocalTime(&t) < 0) return 12 * 3600;
    return t.hour * 3600 + t.minute * 60 + t.second;
}

static void wait_signal(int64_t us) {
    if (us < 0) {
        sceKernelWaitSema(g_sema, 1, NULL);
        return;
    }
    SceUInt t = (SceUInt)(us < 1000 ? 1000 : us);
    sceKernelWaitSema(g_sema, 1, &t);
}

static void kick(void) {
    g_req++;
    if (g_sema >= 0) sceKernelSignalSema(g_sema, 1);
}

/* Settings writes the file from another process: pick up changes. */
static int poll_cfg_file(void) {
    static char text[NL_CFG_MAX];
    int changed = 0;
    lock();
    nl_config c;
    /* A file caught mid-save by the Settings plugin: keep what we have. */
    if (nl_cfg_load(&c, text, sizeof text) != NL_CFG_PARTIAL &&
        sceClibStrncmp(text, g_cfg_text, sizeof text) != 0) {
        g_cfg = c;
        sceClibStrncpy(g_cfg_text, text, sizeof g_cfg_text);
        changed = 1;
    }
    unlock();
    return changed;
}

/* Quick Menu change: read-modify-write so Settings' keys are kept. */
static void cfg_change(const char *key, int value) {
    lock();
    nl_config c;
    if (nl_cfg_update(key, value, &g_cfg, &c, g_cfg_text, sizeof g_cfg_text) >= 0) {
        g_cfg = c;
    } else {
        nl_config_set(&g_cfg, key, value); /* keep working even if the save failed */
    }
    unlock();
}

/* ---------- vitaflux.skprx (worker thread only) ---------- */

static int same(nl_state a, nl_state b) { return a.kelvin == b.kelvin && a.dim == b.dim; }
static int g_last_status = -1;

static void log_status(void) {
    int st = vitafluxGetStatus();
    if (st != g_last_status) {
        nl_log("kernel status 0x%08X\n", st);
        g_last_status = st;
    }
}

static int g_sent_tone = -1;
static int g_sent_bl = -1; /* last backlight permille sent */
static int g_bl_failures;
static int g_last_gains[3];
static int g_test[3] = {-1, -1, -1}; /* diagnostics from the config, see nl_core.h */
static int g_sent_test = -2;

static int test_active(void) { return g_test[0] >= 0 && g_test[1] >= 0 && g_test[2] >= 0; }
static int test_sig(void) { return test_active() ? g_test[0] * 1000000 + g_test[1] * 1000 + g_test[2] : -1; }

static int send(nl_state s, int tone) {
    int g[3];
    nl_gains_tone(s.kelvin, s.dim, tone, g);
    g_sent_tone = tone;
    g_sent_test = test_sig();
    if (test_active()) {
        g[0] = g_test[0];
        g[1] = g_test[1];
        g[2] = g_test[2];
    }
    g_last_gains[0] = g[0];
    g_last_gains[1] = g[1];
    g_last_gains[2] = g[2];
    int r = vitafluxSetGains(g[0], g[1], g[2]);
    if (r >= 0) g_now_k = s.kelvin;
    return r;
}

/* 1 = time is up; 0 = stopping, or (watch_req) the user changed something. */
static int sleep_unless(int64_t us, int watch_req) {
    unsigned req = g_req;
    int64_t end = now_us() + us;
    int ticks = 0;
    while (!g_stop && !(watch_req && g_req != req)) {
        int64_t left = end - now_us();
        if (left <= 0) return 1;
        sceKernelDelayThread((SceUInt)(left > 250000 ? 250000 : left));
        if (watch_req && ++ticks % 8 == 0 && poll_cfg_file()) return 0; /* ~2 s */
    }
    return 0;
}

static int worker(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    int failures = 0, suppress = 0, boot_guard = 0;
    int64_t last_send = 0;
    unsigned boot_req = g_req;

    /* Boot: no kernel call until SceShell and the display have settled. */
    nl_config c0 = cfg_snapshot();
    if (c0.enabled && !c0.apply_at_boot) {
        suppress = 1; /* stays off until the user changes something */
        nl_log("boot: restore after restart is off; waiting for the user\n");
    }
    if (sleep_unless((int64_t)c0.boot_delay_ms * 1000, 1)) {
        boot_guard = c0.enabled && c0.apply_at_boot; /* guard the first apply */
    } else {
        if (g_stop) return 0;
        suppress = 0; /* user is at the Quick Menu or in Settings */
    }

    nl_state cur = {-1, -1}; /* unknown: always send the first target */
    while (!g_stop) {
        unsigned seen = g_req; /* before the snapshot so no change is missed */
        if (poll_cfg_file()) suppress = 0;
        nl_config c = cfg_snapshot();
        if (g_req != boot_req) suppress = 0;

        int sod = sec_of_day();
        int level = suppress ? 0 : nl_level(&c, sod);
        nl_state target = nl_effective(&c, NL_NEUTRAL_K, level);
        g_test[0] = c.test_r;
        g_test[1] = c.test_g;
        g_test[2] = c.test_b;
        if (test_active() && level == 0) level = NL_LEVEL_MAX; /* test shows even when off */
        target = nl_effective(&c, NL_NEUTRAL_K, level);
        /* Night backlight: set once per change (not faded), never during tests. */
        {
            int bl = test_active() ? 1000 : nl_backlight(&c, level);
            if (bl != g_sent_bl && (g_sent_bl >= 0 || bl != 1000)) {
                int r = vitafluxSetBacklight(bl);
                if (r >= 0) {
                    g_sent_bl = bl;
                    sceKernelDelayThread(100000);
                    nl_log("backlight %d/1000 -> kernel status 0x%08X\n", bl, vitafluxGetStatus());
                } else if (g_bl_failures++ < 3) {
                    nl_log("vitafluxSetBacklight(%d) failed 0x%08X\n", bl, r);
                }
            }
        }
        if (cur.kelvin >= 0 && (c.tone != g_sent_tone || test_sig() != g_sent_test))
            cur.kelvin = -1; /* tone or test values changed: re-send now */

        if (!same(target, cur)) {
            int tint = target.kelvin != NL_NEUTRAL_K || target.dim != 0;
            if (boot_guard && tint) write_text(PENDING_PATH, "boot apply in progress\n"); /* crash guard */
            /* First send after start: jump straight there (also undoes anything a
             * previous load left behind). Later changes fade. */
            nl_state from = cur.kelvin < 0 ? target : cur;
            int64_t t0 = now_us(), dur = cur.kelvin < 0 ? 0 : (int64_t)c.fade_ms * 1000;
            for (;;) {
                int64_t el = now_us() - t0;
                nl_state s = {nl_fade(from.kelvin, target.kelvin, el, dur), nl_fade(from.dim, target.dim, el, dur)};
                if (!same(s, cur)) {
                    int r = send(s, c.tone);
                    if (r < 0) {
                        if (failures++ < 5) nl_log("vitafluxSetGains(%d K, dim %d) failed 0x%08X\n", s.kelvin, s.dim, r);
                        break;
                    }
                    cur = s;
                }
                if (same(cur, target) || g_stop || g_req != seen) break;
                wait_signal(FADE_TICK_US);
            }
            last_send = now_us();
            if (same(cur, target) && level % 100 == 0) {
                nl_log("now %d K dim %d tone %d (level %d) -> gains R %d G %d B %d%s\n", cur.kelvin, cur.dim,
                       c.tone, level, g_last_gains[0], g_last_gains[1], g_last_gains[2],
                       test_active() ? " [TEST]" : "");
                sceKernelDelayThread(100000);
                log_status();
            }
            if (boot_guard && same(cur, target)) {
                sleep_unless(3000000, 0); /* survived the first apply */
                sceIoRemove(PENDING_PATH);
                boot_guard = 0;
            }
            if (!same(cur, target)) wait_signal(POLL_US); /* failed: don't spin */
            continue;
        }
        boot_guard = 0;
        g_now_k = cur.kelvin;

        /* Sleep until: the next schedule step, the next poll, or the next re-send. */
        int64_t wait = POLL_US;
        int64_t step = (int64_t)nl_level_next_change(&c, sod, 60) * 1000000;
        if (step < wait) wait = step;
        int tinted = cur.kelvin != NL_NEUTRAL_K || cur.dim != 0;
        if (tinted && c.reapply_ms > 0) {
            /* The system can rewrite the colour matrix (sleep/resume): re-send. */
            int64_t period = (int64_t)c.reapply_ms * 1000, since = now_us() - last_send;
            if (since >= period) {
                send(cur, c.tone);
                last_send = now_us();
                since = 0;
                log_status();
            }
            if (period - since < wait) wait = period - since;
        }
        if (g_req == seen) wait_signal(wait);
    }

    if (cur.kelvin >= 0 && (cur.kelvin != NL_NEUTRAL_K || cur.dim != 0)) {
        nl_state base = {NL_NEUTRAL_K, 0};
        send(base, NL_TONE_NATURAL);
    }
    if (g_sent_bl >= 0 && g_sent_bl != 1000) {
        vitafluxSetBacklight(1000);
    }
    return 0;
}

/* ---------- Quick Menu UI ---------- */

static void refresh_labels(void) {
    nl_config c = cfg_snapshot();
    char buf[96];
    if (g_loaded & LOADED_TITLE) {
        nl_label_title(&c, buf, sizeof buf);
        QuickMenuRebornSetWidgetLabel(TITLE_ID, buf);
    }
    if (g_loaded & LOADED_DETAIL) {
        nl_label_detail(&c, g_now_k, buf, sizeof buf);
        QuickMenuRebornSetWidgetLabel(DETAIL_ID, buf);
    }
    if (g_loaded & LOADED_TONE) {
        nl_label_tone(&c, buf, sizeof buf);
        QuickMenuRebornSetWidgetLabel(TONE_LABEL_ID, buf);
    }
}

static float steps_to_raw(int steps) {
    return (float)steps * g_slider_scale / (float)NL_SLIDER_STEPS;
}

static BUTTON_HANDLER(on_check) {
    (void)id;
    (void)hash;
    (void)userDat;
    int on = QuickMenuRebornGetCheckboxValue(CHECK_ID) > 0;
    nl_log("switch event 0x%X -> %s\n", (unsigned)eventId, on ? "on" : "off");
    cfg_change("enabled", on);
    QuickMenuRebornSaveCheckBoxState(CHECK_ID, on);
    if (on && sceIoRemove(PENDING_PATH) >= 0) nl_log("cleared boot guard\n");
    refresh_labels();
    kick();
}

static BUTTON_HANDLER(on_slider) {
    (void)hash;
    (void)userDat;
    float raw = QuickMenuRebornGetSlidebarValue(id);
    nl_config c = cfg_snapshot();
    int k = nl_steps_to_kelvin(&c, nl_raw_to_steps(raw, g_slider_scale));
    nl_log("slider event 0x%X raw=%d/1000 of scale %d -> %d K\n", (unsigned)eventId,
           (int)(raw * 1000.0f), (int)g_slider_scale, k);
    cfg_change("kelvin", k);
    refresh_labels();
    kick();
}

static BUTTON_HANDLER(on_tone) {
    (void)hash;
    (void)userDat;
    float raw = QuickMenuRebornGetSlidebarValue(id);
    int t = nl_raw_to_tone(raw, g_slider_scale);
    nl_log("tone event 0x%X raw=%d/1000 of scale %d -> tone %d\n", (unsigned)eventId,
           (int)(raw * 1000.0f), (int)g_slider_scale, t);
    cfg_change("tone", t);
    refresh_labels();
    kick();
}

static ONLOAD_HANDLER(on_tone_load) {
    (void)id;
    /* Same bar type as the warmth slider, so its probed scale applies. */
    QuickMenuRebornSetSlidebarValue(TONE_SLIDER_ID, nl_tone_to_raw(cfg_snapshot().tone, g_slider_scale));
}

static ONLOAD_HANDLER(on_tone_label_load) {
    (void)id;
    g_loaded |= LOADED_TONE;
    refresh_labels();
}

static ONLOAD_HANDLER(on_title_load) {
    (void)id;
    poll_cfg_file(); /* show what Settings last saved */
    QuickMenuRebornSaveCheckBoxState(CHECK_ID, cfg_snapshot().enabled);
    g_loaded |= LOADED_TITLE;
    refresh_labels();
}

static ONLOAD_HANDLER(on_detail_load) {
    (void)id;
    g_loaded |= LOADED_DETAIL;
    refresh_labels();
}

static ONLOAD_HANDLER(on_slider_load) {
    (void)id;
    g_loaded |= LOADED_SLIDER;
    if (!g_scale_probed) {
        /* The bar's full-scale value isn't documented. Ask for 50 and see
         * what sticks: 50 back means 0..100, 1 back means 0..1. */
        g_scale_probed = 1;
        if (QuickMenuRebornSetSlidebarValue(SLIDER_ID, 50.0f) >= 0) {
            float r = QuickMenuRebornGetSlidebarValue(SLIDER_ID);
            if (r > 1.5f) g_slider_scale = 100.0f;
            else if (r > 0.0f) g_slider_scale = r; /* clamped to max */
            nl_log("slider probe: set 50, read %d/1000 -> scale %d\n", (int)(r * 1000.0f),
                   (int)g_slider_scale);
        }
    }
    nl_config c = cfg_snapshot();
    QuickMenuRebornSetSlidebarValue(SLIDER_ID, steps_to_raw(nl_kelvin_to_steps(&c, c.kelvin)));
}

static ONLOAD_HANDLER(on_menu_delete) {
    (void)id;
    g_loaded = 0;
}

static void remove_widgets(void) {
    g_loaded = 0;
    while (g_created > 0) QuickMenuRebornUnregisterWidget(g_widgets[--g_created]);
}

static int add(const char *wid, const char *parent, QMRWidgetType type, float w, float h, float x) {
    if (!QuickMenuRebornRegisterWidget(wid, parent, type)) return -1;
    g_widgets[g_created++] = wid;
    QuickMenuRebornSetWidgetSize(wid, w, h, 0, 0);
    QuickMenuRebornSetWidgetColor(wid, 1, 1, 1, type == plane ? 0 : 1);
    QuickMenuRebornSetWidgetPosition(wid, x, 0, 0, 0);
    return 0;
}

/* ---------- module ---------- */

int module_start(SceSize args, const void *argp);
int _start(SceSize args, const void *argp) __attribute__((weak, alias("module_start")));

int module_start(SceSize args, const void *argp) {
    (void)args;
    (void)argp;
    nl_log_rotate(LOG_PATH, LOG_PATH ".old", 64 * 1024);
    nl_cfg_load(&g_cfg, g_cfg_text, sizeof g_cfg_text);

    /* Crash guard: if the last boot-time apply never finished, don't try again. */
    if (file_exists(PENDING_PATH)) {
        nl_cfg_update("apply_at_boot", 0, &g_cfg, &g_cfg, g_cfg_text, sizeof g_cfg_text);
        sceIoRemove(PENDING_PATH);
        nl_log("previous boot apply did not finish: apply_at_boot disabled\n");
    }
    nl_log("start: enabled=%d mode=%d kelvin=%d dim=%d sched=%d-%d/%d boot=%d\n", g_cfg.enabled,
           g_cfg.mode, g_cfg.kelvin, g_cfg.dim, g_cfg.on_min, g_cfg.off_min, g_cfg.transition_min,
           g_cfg.apply_at_boot);

    g_mutex = sceKernelCreateMutex("VitaFluxCfg", 0, 0, NULL);
    g_sema = sceKernelCreateSema("VitaFluxWake", 0, 0, 1, NULL);
    if (g_mutex < 0 || g_sema < 0) {
        nl_log("mutex/sema failed 0x%08X 0x%08X\n", g_mutex, g_sema);
        goto fail;
    }

    /* QuickMenuReborn restores the checkbox from this on every open. */
    QuickMenuRebornSaveCheckBoxState(CHECK_ID, g_cfg.enabled);

    /* The separator uses a style from SceShell's own resources: optional, since
     * it may not exist on every firmware / QuickMenuReborn build. */
    int have_sep = 0;
    if (QuickMenuRebornRegisterWidgetFromStyleHash(SEP_ID, NULL, "plane", SEPARATOR_STYLE)) {
        g_widgets[g_created++] = SEP_ID;
        have_sep = 1;
        QuickMenuRebornSetWidgetSize(SEP_ID, SCE_PLANE_WIDTH, SCE_SEPARATOR_HEIGHT, 0, 0);
        QuickMenuRebornSetWidgetColor(SEP_ID, 1, 1, 1, 1);
        QuickMenuRebornAssignOnDeleteHandler(on_menu_delete, SEP_ID);
    } else {
        nl_log("quick menu: separator not available, skipping it\n");
    }

    {
        static const struct {
            const char *id, *parent;
            QMRWidgetType type;
            float w, h, x;
        } k_rows[] = {
            {ROW_ID, NULL, plane, SCE_PLANE_WIDTH, 80, 0},
            {TITLE_ID, ROW_ID, text, 500, 75, -255},
            {CHECK_ID, ROW_ID, check_box, 48, 48, 350},
            {SLIDER_ID, NULL, slidebar, 760, 70, 0},
            {DETAIL_ID, NULL, text, SCE_PLANE_WIDTH, 50, 0},
            {TONE_SLIDER_ID, NULL, slidebar, 760, 70, 0},
            {TONE_LABEL_ID, NULL, text, SCE_PLANE_WIDTH, 50, 0},
        };
        int ok = 1;
        for (unsigned i = 0; ok && i < sizeof k_rows / sizeof k_rows[0]; i++) {
            if (add(k_rows[i].id, k_rows[i].parent, k_rows[i].type, k_rows[i].w, k_rows[i].h, k_rows[i].x) < 0) {
                nl_log("quick menu: registering %s failed\n", k_rows[i].id);
                ok = 0;
            }
        }
        if (ok) {
            QuickMenuRebornSetWidgetLabel(TITLE_ID, "vitaflux");
            QuickMenuRebornSetWidgetLabel(DETAIL_ID, "Intensity");
            QuickMenuRebornSetWidgetLabel(TONE_LABEL_ID, "Tone");
            QuickMenuRebornAssignOnLoadHandler(on_title_load, TITLE_ID);
            QuickMenuRebornAssignOnLoadHandler(on_detail_load, DETAIL_ID);
            QuickMenuRebornAssignOnLoadHandler(on_slider_load, SLIDER_ID);
            QuickMenuRebornAssignOnLoadHandler(on_tone_load, TONE_SLIDER_ID);
            QuickMenuRebornAssignOnLoadHandler(on_tone_label_load, TONE_LABEL_ID);
            if (!have_sep) QuickMenuRebornAssignOnDeleteHandler(on_menu_delete, ROW_ID); /* menu-close notice */
            QuickMenuRebornAssignDefaultCheckBoxRecall(CHECK_ID);
            QuickMenuRebornRegisterEventHanlder(CHECK_ID, QMR_BUTTON_RELEASE_ID, on_check, NULL);
            QuickMenuRebornRegisterEventHanlder(SLIDER_ID, QMR_SLIDEBAR_RELEASE_ID, on_slider, NULL);
            QuickMenuRebornRegisterEventHanlder(TONE_SLIDER_ID, QMR_SLIDEBAR_RELEASE_ID, on_tone, NULL);
            nl_log("quick menu: %d entries registered\n", g_created);
        } else {
            /* No Quick Menu controls, but Settings and the schedule still work. */
            remove_widgets();
            nl_log("quick menu: entries unavailable; Settings and schedule still apply\n");
        }
    }

    /* The worker sleeps through boot_delay_ms before any kernel call. */
    g_thread = sceKernelCreateThread("VitaFlux", worker, 0x10000100, 0x4000, 0, 0, NULL);
    if (g_thread < 0 || sceKernelStartThread(g_thread, 0, NULL) < 0) {
        nl_log("worker thread failed 0x%08X\n", g_thread);
        if (g_thread >= 0) sceKernelDeleteThread(g_thread);
        g_thread = -1;
        goto fail;
    }
    return SCE_KERNEL_START_SUCCESS;

fail:
    remove_widgets();
    if (g_sema >= 0) sceKernelDeleteSema(g_sema);
    if (g_mutex >= 0) sceKernelDeleteMutex(g_mutex);
    g_sema = g_mutex = -1;
    return SCE_KERNEL_START_FAILED;
}

int module_stop(SceSize args, const void *argp) {
    (void)args;
    (void)argp;
    g_stop = 1;
    if (g_thread >= 0) {
        sceKernelSignalSema(g_sema, 1);
        SceUInt timeout = 2000000;
        sceKernelWaitThreadEnd(g_thread, NULL, &timeout); /* worker restores the baseline */
        sceKernelDeleteThread(g_thread);
        g_thread = -1;
    }
    remove_widgets();
    if (g_sema >= 0) sceKernelDeleteSema(g_sema);
    if (g_mutex >= 0) sceKernelDeleteMutex(g_mutex);
    g_sema = g_mutex = -1;
    return SCE_KERNEL_STOP_SUCCESS;
}
