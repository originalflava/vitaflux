/* nl_core.c - see nl_core.h. No libc: the plugins link with -nostdlib. */
#include "nl_core.h"
#include "nl_blackbody.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int mini(int a, int b) { return a < b ? a : b; }
static int wrap_day(int s) {
    s %= NL_DAY_SEC;
    return s < 0 ? s + NL_DAY_SEC : s;
}

void nl_config_default(nl_config *c) {
    c->rev = NL_CFG_REV;
    c->enabled = 0;
    c->mode = NL_MODE_ALWAYS;
    c->kelvin = 2700;       /* amber, like a phone's night light at ~2/3 */
    c->least_kelvin = 4000; /* slider left end: subtle */
    c->most_kelvin = 1900;  /* slider right end: candle-orange, no blue */
    c->dim = 0;
    c->tone = NL_TONE_AMBER;
    c->backlight = 1000;
    c->test_r = c->test_g = c->test_b = -1;
    c->on_min = 21 * 60;
    c->off_min = 7 * 60;
    c->transition_min = 30;
    c->fade_ms = 400;
    c->reapply_ms = 5000;
    c->apply_at_boot = 1;
    c->boot_delay_ms = 15000;
}

void nl_config_migrate(nl_config *c) {
    if (c->rev < 2) {
        /* v2: warmer slider range, dimming off by default (it was too dark). */
        nl_config d;
        nl_config_default(&d);
        c->least_kelvin = d.least_kelvin;
        c->most_kelvin = d.most_kelvin;
        c->dim = d.dim;
        if (c->kelvin > 3000) c->kelvin = d.kelvin; /* was too yellow */
    }
    if (c->rev < 3) {
        /* v3: tone went from stop numbers 0..4 to a continuous 0..400. */
        if (c->tone > 0 && c->tone <= 4) c->tone *= NL_TONE_STEP;
    }
    c->rev = NL_CFG_REV;
    nl_config_sanitize(c);
}

void nl_config_sanitize(nl_config *c) {
    c->enabled = c->enabled ? 1 : 0;
    c->mode = c->mode == NL_MODE_SCHEDULE ? NL_MODE_SCHEDULE : NL_MODE_ALWAYS;
    c->least_kelvin = clampi(c->least_kelvin, NL_MIN_K + 100, NL_NEUTRAL_K);
    c->most_kelvin = clampi(c->most_kelvin, NL_MIN_K, c->least_kelvin - 100);
    c->kelvin = clampi(c->kelvin, c->most_kelvin, c->least_kelvin);
    c->dim = clampi(c->dim, 0, NL_DIM_MAX);
    c->tone = clampi(c->tone, NL_TONE_NATURAL, NL_TONE_RED);
    c->backlight = clampi(c->backlight, 350, 1000);
    c->test_r = c->test_r < 0 ? -1 : clampi(c->test_r, 0, 1000);
    c->test_g = c->test_g < 0 ? -1 : clampi(c->test_g, 0, 1000);
    c->test_b = c->test_b < 0 ? -1 : clampi(c->test_b, 0, 1000);
    c->on_min = clampi(c->on_min, 0, 1439);
    c->off_min = clampi(c->off_min, 0, 1439);
    c->transition_min = clampi(c->transition_min, 0, 180);
    c->fade_ms = clampi(c->fade_ms, 0, 5000);
    c->reapply_ms = c->reapply_ms <= 0 ? 0 : clampi(c->reapply_ms, 1000, 60000);
    c->apply_at_boot = c->apply_at_boot ? 1 : 0;
    c->boot_delay_ms = clampi(c->boot_delay_ms, 5000, 120000);
}

/* ---- key table ---- */

static const struct {
    const char *key;
    size_t off;
} k_keys[] = {
    {"rev", offsetof(nl_config, rev)},
    {"enabled", offsetof(nl_config, enabled)},
    {"mode", offsetof(nl_config, mode)},
    {"kelvin", offsetof(nl_config, kelvin)},
    {"least_kelvin", offsetof(nl_config, least_kelvin)},
    {"most_kelvin", offsetof(nl_config, most_kelvin)},
    {"dim", offsetof(nl_config, dim)},
    {"tone", offsetof(nl_config, tone)},
    {"backlight", offsetof(nl_config, backlight)},
    {"test_r", offsetof(nl_config, test_r)},
    {"test_g", offsetof(nl_config, test_g)},
    {"test_b", offsetof(nl_config, test_b)},
    {"on_min", offsetof(nl_config, on_min)},
    {"off_min", offsetof(nl_config, off_min)},
    {"transition_min", offsetof(nl_config, transition_min)},
    {"fade_ms", offsetof(nl_config, fade_ms)},
    {"reapply_ms", offsetof(nl_config, reapply_ms)},
    {"apply_at_boot", offsetof(nl_config, apply_at_boot)},
    {"boot_delay_ms", offsetof(nl_config, boot_delay_ms)},
};
#define NKEYS (sizeof k_keys / sizeof k_keys[0])

static int streq(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

static int find_key(const char *key) {
    if (!key) return -1;
    for (int i = 0; i < (int)NKEYS; i++)
        if (streq(key, k_keys[i].key)) return i;
    return -1;
}

int nl_config_get(const nl_config *c, const char *key, int *value) {
    int i = find_key(key);
    if (i < 0 || !value) return -1;
    *value = *(const int *)((const char *)c + k_keys[i].off);
    return 0;
}

int nl_config_set(nl_config *c, const char *key, int value) {
    int i = find_key(key);
    if (i < 0) return -1;
    *(int *)((char *)c + k_keys[i].off) = value;
    nl_config_sanitize(c);
    return 0;
}

/* ---- parsing ---- */

static int key_is(const char *p, const char *key, const char **val) {
    while (*key) {
        if (*p != *key) return 0;
        p++, key++;
    }
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '=') return 0;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    *val = p;
    return 1;
}

static int parse_int(const char *p, int *out) {
    int neg = 0, any = 0;
    long v = 0;
    if (*p == '-') neg = 1, p++;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (*p - '0');
        if (v > 1000000) return 0;
        p++, any = 1;
    }
    if (!any) return 0;
    *out = (int)(neg ? -v : v);
    return 1;
}

int nl_config_text_complete(const char *text) {
    if (!text || !*text) return 0;
    const char *end = text;
    while (*end) end++;
    int v;
    /* nl_config_format writes boot_delay_ms last, then a newline */
    return end[-1] == '\n' && nl_kv_get(text, k_keys[NKEYS - 1].key, &v) == 0;
}

int nl_kv_get(const char *text, const char *key, int *value) {
    const char *line = text;
    while (line && *line) {
        while (*line == ' ' || *line == '\t' || *line == '\r' || *line == '\n') line++;
        const char *val;
        if (*line != '#' && key_is(line, key, &val) && parse_int(val, value)) return 0;
        while (*line && *line != '\n') line++;
    }
    return -1;
}

void nl_config_parse(nl_config *c, const char *text) {
    const char *line = text;
    while (line && *line) {
        while (*line == ' ' || *line == '\t' || *line == '\r' || *line == '\n') line++;
        if (*line && *line != '#') {
            for (size_t i = 0; i < NKEYS; i++) {
                const char *val;
                int v;
                if (key_is(line, k_keys[i].key, &val) && parse_int(val, &v)) {
                    *(int *)((char *)c + k_keys[i].off) = v;
                    break;
                }
            }
        }
        while (*line && *line != '\n') line++;
    }
    nl_config_sanitize(c);
}

/* ---- formatting ---- */

typedef struct {
    char *p;
    size_t left;
    int overflow;
} sbuf;

static void put_s(sbuf *b, const char *s) {
    while (*s) {
        if (b->left <= 1) {
            b->overflow = 1;
            return;
        }
        *b->p++ = *s++;
        b->left--;
    }
}

static void put_i(sbuf *b, int v) {
    char tmp[12];
    int n = 0;
    unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    do {
        tmp[n++] = (char)('0' + u % 10);
        u /= 10;
    } while (u);
    if (v < 0) tmp[n++] = '-';
    char out[13];
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    out[n] = 0;
    put_s(b, out);
}

int nl_config_format(const nl_config *c, char *buf, size_t size) {
    if (!size) return -1;
    sbuf b = {buf, size, 0};
    put_s(&b, "# vitaflux settings. Written by the Quick Menu and Settings plugins.\n"
              "# mode: 0 = always on (24/7), 1 = schedule. Times are minutes after midnight.\n");
    for (size_t i = 0; i < NKEYS; i++) {
        put_s(&b, k_keys[i].key);
        put_s(&b, "=");
        put_i(&b, *(const int *)((const char *)c + k_keys[i].off));
        put_s(&b, "\n");
    }
    *b.p = 0;
    return b.overflow ? -1 : (int)(b.p - buf);
}

/* ---- slider ---- */

int nl_steps_to_kelvin(const nl_config *c, int steps) {
    steps = clampi(steps, 0, NL_SLIDER_STEPS);
    int span = c->least_kelvin - c->most_kelvin;
    int k = c->least_kelvin - (span * steps + NL_SLIDER_STEPS / 2) / NL_SLIDER_STEPS;
    return clampi(k, c->most_kelvin, c->least_kelvin);
}

int nl_kelvin_to_steps(const nl_config *c, int kelvin) {
    int span = c->least_kelvin - c->most_kelvin;
    if (span <= 0) return 0;
    kelvin = clampi(kelvin, c->most_kelvin, c->least_kelvin);
    return ((c->least_kelvin - kelvin) * NL_SLIDER_STEPS + span / 2) / span;
}

int nl_raw_to_steps(float raw, float full_scale) {
    if (!(full_scale > 0.0f)) return 0;
    if (!(raw > 0.0f)) return 0; /* also catches NaN */
    float s = raw / full_scale * (float)NL_SLIDER_STEPS + 0.5f;
    if (s >= (float)NL_SLIDER_STEPS) return NL_SLIDER_STEPS;
    return (int)s;
}

/* ---- schedule ---- */

/* Night window [on, off) with ramps of length t at each end. */
static void window(const nl_config *c, int *len, int *ramp) {
    *len = wrap_day((c->off_min - c->on_min) * 60);
    if (*len == 0) *len = NL_DAY_SEC; /* on == off: night all day */
    *ramp = mini(c->transition_min * 60, *len / 2);
}

int nl_level(const nl_config *c, int sec_of_day) {
    if (!c->enabled) return 0;
    if (c->mode == NL_MODE_ALWAYS) return NL_LEVEL_MAX;
    int len, ramp;
    window(c, &len, &ramp);
    int p = wrap_day(sec_of_day - c->on_min * 60);
    if (p >= len) return 0;
    if (ramp <= 0 || len == NL_DAY_SEC) return NL_LEVEL_MAX;
    int up = p < ramp ? (int)((int64_t)p * NL_LEVEL_MAX / ramp) : NL_LEVEL_MAX;
    int down = len - p <= ramp ? (int)((int64_t)(len - p) * NL_LEVEL_MAX / ramp) : NL_LEVEL_MAX;
    return mini(up, down);
}

int nl_level_next_change(const nl_config *c, int sec_of_day, int cap_sec) {
    if (!c->enabled || c->mode == NL_MODE_ALWAYS) return cap_sec;
    int len, ramp;
    window(c, &len, &ramp);
    if (len == NL_DAY_SEC) return cap_sec;
    int p = wrap_day(sec_of_day - c->on_min * 60);
    int wait;
    if (p >= len) wait = NL_DAY_SEC - p;          /* day: until the night starts */
    else if (p < ramp || len - p <= ramp) wait = 1; /* ramping: keep stepping */
    else wait = len - ramp - p;                     /* full night: until the ramp down */
    return clampi(wait, 1, cap_sec);
}

nl_state nl_effective(const nl_config *c, int baseline_k, int level) {
    nl_state s;
    level = clampi(level, 0, NL_LEVEL_MAX);
    s.kelvin = baseline_k + (int)((int64_t)(c->kelvin - baseline_k) * level / NL_LEVEL_MAX);
    /* Dim in proportion to how far below the baseline we are, reaching
     * c->dim at the warm end of the slider. */
    int span = baseline_k - c->most_kelvin, warm = baseline_k - s.kelvin;
    s.dim = (span > 0 && warm > 0) ? (int)((int64_t)c->dim * mini(warm, span) / span) : 0;
    return s;
}

/* Integer square root (permille inputs, so values stay small). */
static int isqrt(int v) {
    int r = 0;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
}

/* x^1.5 and x^2 on permille values (1000 = 1.0). */
static int pow15(int x) { return x * isqrt(x * 1000) / 1000; }
static int pow2(int x) { return x * x / 1000; }
static int pow3(int x) { return pow2(x) * x / 1000; }
static int pow4(int x) { return pow2(pow2(x)); }
static int pow5(int x) { return pow4(x) * x / 1000; }

/* Apply one named tone stop (0..4) to sRGB-encoded white-point weights. */
static void tone_stop(int stop, const int w[3], int out[3]) {
    out[0] = w[0];
    switch (stop) {
    case 0: out[1] = w[1];       out[2] = w[2];       break; /* Natural */
    case 1: out[1] = pow15(w[1]); out[2] = w[2];       break; /* Amber   */
    case 2: out[1] = pow2(w[1]);  out[2] = pow15(w[2]); break; /* Sunset  */
    case 3: out[1] = pow3(w[1]);  out[2] = pow2(w[2]);  break; /* Ember   */
    default: out[1] = pow5(w[1]); out[2] = pow4(w[2]);  break; /* Red     */
    }
}

void nl_gains_tone(int kelvin, int dim, int tone, int out[3]) {
    kelvin = clampi(kelvin, NL_MIN_K, NL_NEUTRAL_K);
    dim = clampi(dim, 0, NL_DIM_MAX);
    tone = clampi(tone, NL_TONE_NATURAL, NL_TONE_RED);
    int i = (kelvin - NL_MIN_K) / 100, frac = (kelvin - NL_MIN_K) % 100;
    int w[3];
    for (int ch = 0; ch < 3; ch++) {
        int a = nl_blackbody[i][ch];
        int b = i < 55 ? nl_blackbody[i + 1][ch] : a;
        w[ch] = a + (b - a) * frac / 100;
    }
    int lo = tone / NL_TONE_STEP, t = tone % NL_TONE_STEP;
    int x[3], y[3];
    tone_stop(lo, w, x);
    if (t) tone_stop(lo + 1, w, y);
    for (int ch = 0; ch < 3; ch++) {
        int v = t ? x[ch] + (y[ch] - x[ch]) * t / NL_TONE_STEP : x[ch];
        out[ch] = v * (NL_GAIN_ONE - dim) / NL_GAIN_ONE;
    }
}

void nl_gains(int kelvin, int dim, int out[3]) { nl_gains_tone(kelvin, dim, NL_TONE_NATURAL, out); }

int nl_backlight(const nl_config *c, int level) {
    level = clampi(level, 0, NL_LEVEL_MAX);
    int v = 1000 - (1000 - c->backlight) * level / NL_LEVEL_MAX;
    v = (v + 25) / 50 * 50;
    return clampi(v, 350, 1000);
}

int nl_fade(int from, int to, int64_t elapsed_us, int64_t duration_us) {
    if (duration_us <= 0 || elapsed_us >= duration_us) return to;
    if (elapsed_us <= 0) return from;
    return from + (int)(((int64_t)(to - from) * elapsed_us) / duration_us);
}

/* ---- labels ---- */

void nl_format_hhmm(int m, char out[6]) {
    m = clampi(m, 0, 1439);
    out[0] = (char)('0' + m / 600);
    out[1] = (char)('0' + (m / 60) % 10);
    out[2] = ':';
    out[3] = (char)('0' + (m % 60) / 10);
    out[4] = (char)('0' + m % 10);
    out[5] = 0;
}

void nl_label_title(const nl_config *c, char *buf, size_t size) {
    if (!size) return;
    sbuf b = {buf, size, 0};
    if (!c->enabled) put_s(&b, "vitaflux: Off");
    else if (c->mode == NL_MODE_ALWAYS) put_s(&b, "vitaflux: On");
    else {
        char a[6], z[6];
        nl_format_hhmm(c->on_min, a);
        nl_format_hhmm(c->off_min, z);
        put_s(&b, "vitaflux: ");
        put_s(&b, a);
        put_s(&b, "-");
        put_s(&b, z);
    }
    *b.p = 0;
}

void nl_label_detail(const nl_config *c, int now_kelvin, char *buf, size_t size) {
    if (!size) return;
    sbuf b = {buf, size, 0};
    put_s(&b, "Intensity  ");
    put_i(&b, c->kelvin);
    put_s(&b, " K");
    if (c->dim > 0) {
        put_s(&b, ", dims ");
        put_i(&b, c->dim / 10);
        put_s(&b, "%");
    }
    if (c->enabled && c->mode == NL_MODE_SCHEDULE && now_kelvin > 0 && now_kelvin != c->kelvin) {
        put_s(&b, "  (now ");
        put_i(&b, now_kelvin);
        put_s(&b, " K)");
    }
    *b.p = 0;
}

/* ---- tone slider ---- */

int nl_raw_to_tone(float raw, float full_scale) {
    if (!(full_scale > 0.0f) || !(raw > 0.0f)) return NL_TONE_NATURAL; /* also NaN */
    float t = raw / full_scale * (float)NL_TONE_RED + 0.5f;
    if (t >= (float)NL_TONE_RED) return NL_TONE_RED;
    return (int)t;
}

float nl_tone_to_raw(int tone, float full_scale) {
    tone = clampi(tone, NL_TONE_NATURAL, NL_TONE_RED);
    return (float)tone * full_scale / (float)NL_TONE_RED;
}

const char *nl_tone_name(int tone) {
    static const char *const names[] = {"Natural", "Amber", "Sunset", "Ember", "Red"};
    tone = clampi(tone, NL_TONE_NATURAL, NL_TONE_RED);
    return names[(tone + NL_TONE_STEP / 2) / NL_TONE_STEP];
}

void nl_label_tone(const nl_config *c, char *buf, size_t size) {
    if (!size) return;
    sbuf b = {buf, size, 0};
    put_s(&b, "Tone  ");
    put_s(&b, nl_tone_name(c->tone));
    *b.p = 0;
}
