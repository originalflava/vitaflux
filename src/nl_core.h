/*
 * nl_core.h - Night Light logic with no Vita dependencies.
 * Shared by the Quick Menu plugin, the Settings plugin and the host tests.
 * Integers only.
 */
#ifndef NL_CORE_H
#define NL_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NL_NEUTRAL_K 6500 /* neutral white: no tint */
#define NL_MIN_K 1000     /* warmest the table goes */
#define NL_SLIDER_STEPS 1000
#define NL_LEVEL_MAX 1000 /* schedule level: 0 = day, 1000 = full night */
#define NL_DIM_MAX 600    /* never dim more than 60% */
#define NL_DAY_SEC 86400

enum { NL_MODE_ALWAYS = 0, NL_MODE_SCHEDULE = 1 };
/* Tone: how green/blue fall off with warmth. Natural = blackbody (f.lux look,
 * reads yellowish); Amber = green^1.5 (phone-style); Sunset = green^2, blue^1.5. */
/* Tones, from mildest to strongest. Values are stored in the config, so
 * existing ones never change; new tones are appended. */
enum { NL_TONE_NATURAL = 0, NL_TONE_AMBER = 100, NL_TONE_SUNSET = 200, NL_TONE_EMBER = 300, NL_TONE_RED = 400 };
/* tone is continuous 0..NL_TONE_RED: values between two named stops blend them. */
#define NL_TONE_STEP 100

/* Bump when defaults change in a way saved configs should pick up. */
#define NL_CFG_REV 3

typedef struct {
    int rev;            /* config revision (NL_CFG_REV) */
    int enabled;        /* master switch (Quick Menu + Settings) */
    int mode;           /* NL_MODE_ALWAYS (24/7) or NL_MODE_SCHEDULE */
    int kelvin;         /* night temperature (slider) */
    int least_kelvin;   /* slider left end (least warm) */
    int most_kelvin;    /* slider right end (warmest) */
    int dim;            /* permille dimming at most_kelvin, scales with warmth */
    int tone;           /* 0..NL_TONE_RED, named stops NL_TONE_* */
    int backlight;      /* night backlight, permille of Sony's levels (1000 = normal, min 350) */
    int test_r, test_g, test_b; /* diagnostics: fixed gains (permille) while all >= 0; -1 = off */
    int on_min;         /* schedule: minute of day the night starts */
    int off_min;        /* schedule: minute of day the night ends */
    int transition_min; /* schedule: ramp length at each end */
    int fade_ms;        /* transition for manual changes, 0 = instant */
    int reapply_ms;     /* re-send while tinted (sleep/resume), 0 = never */
    int apply_at_boot;  /* turn back on after reboot if enabled */
    int boot_delay_ms;  /* wait after SceShell start before boot apply */
} nl_config;

void nl_config_default(nl_config *c);
void nl_config_sanitize(nl_config *c);
/* Bring a config saved by an older version up to date. */
void nl_config_migrate(nl_config *c);
/* Parses key=value lines; unknown keys and bad values are ignored. */
void nl_config_parse(nl_config *c, const char *text);
/* Returns bytes written (excluding NUL) or -1 if buf is too small. */
/* 1 if text looks like a whole file written by nl_config_format (its last key
 * and a final newline are there), 0 if it may be cut short. */
int nl_config_text_complete(const char *text);
int nl_config_format(const nl_config *c, char *buf, size_t size);
/* Get/set one key by name (Settings registry bridge). 0 ok, -1 unknown. */
int nl_config_get(const nl_config *c, const char *key, int *value);
int nl_config_set(nl_config *c, const char *key, int value);

/* Read one integer "key=value" line from arbitrary text. 0 ok, -1 missing. */
int nl_kv_get(const char *text, const char *key, int *value);

/* Slider position in 0..NL_SLIDER_STEPS (0 = least warm, max = warmest). */
int nl_steps_to_kelvin(const nl_config *c, int steps);
int nl_kelvin_to_steps(const nl_config *c, int kelvin);
/* Slider widget raw value -> steps, given the widget's full-scale value. */
int nl_raw_to_steps(float raw, float full_scale);

/* How "night" it is at sec_of_day (0..86399), 0..NL_LEVEL_MAX.
 * Off -> 0, always mode -> max, schedule -> ramps at both ends. */
int nl_level(const nl_config *c, int sec_of_day);
/* Seconds until nl_level next changes (for sleeping), capped at cap_sec. */
int nl_level_next_change(const nl_config *c, int sec_of_day, int cap_sec);

/* Display state for a given level. baseline_k = neutral (6500). */
typedef struct {
    int kelvin;
    int dim; /* permille */
} nl_state;
nl_state nl_effective(const nl_config *c, int baseline_k, int level);

/* Per-channel colour-matrix gains in permille (1000 = unchanged) for a
 * temperature and dim level: blackbody white point x (1000 - dim). */
#define NL_GAIN_ONE 1000
void nl_gains(int kelvin, int dim, int out[3]); /* NL_TONE_NATURAL */
void nl_gains_tone(int kelvin, int dim, int tone, int out[3]);

/* Backlight permille to request at a given night level, in 50-permille
 * steps so a schedule ramp doesn't rewrite the table every second. */
int nl_backlight(const nl_config *c, int level);

/* Linear fade from -> to. elapsed >= duration returns to. */
int nl_fade(int from, int to, int64_t elapsed_us, int64_t duration_us);

/* UI text. */
void nl_label_title(const nl_config *c, char *buf, size_t size);
void nl_label_detail(const nl_config *c, int now_kelvin, char *buf, size_t size);
/* Tone slider: raw bar value -> tone 0..NL_TONE_RED (continuous), and back. */
int nl_raw_to_tone(float raw, float full_scale);
float nl_tone_to_raw(int tone, float full_scale);
const char *nl_tone_name(int tone); /* nearest named stop */
void nl_label_tone(const nl_config *c, char *buf, size_t size); /* "Tone  Amber" */
void nl_format_hhmm(int minute_of_day, char out[6]);

#ifdef __cplusplus
}
#endif
#endif
