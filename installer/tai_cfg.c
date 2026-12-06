#include "tai_cfg.h"

#include <string.h>

typedef struct {
    const char *p; /* line start */
    size_t n;      /* length without line ending */
    size_t full;   /* length with line ending */
} line_t;

static int next_line(const char *cfg, size_t len, size_t *pos, line_t *l) {
    if (*pos >= len) return 0;
    const char *s = cfg + *pos;
    size_t i = 0;
    while (*pos + i < len && s[i] != '\n') i++;
    l->p = s;
    l->full = i + (*pos + i < len ? 1 : 0);
    l->n = i;
    if (l->n && s[l->n - 1] == '\r') l->n--;
    *pos += l->full;
    return 1;
}

/* trimmed view */
static void trim(const char **p, size_t *n) {
    while (*n && (**p == ' ' || **p == '\t')) (*p)++, (*n)--;
    while (*n && ((*p)[*n - 1] == ' ' || (*p)[*n - 1] == '\t' || (*p)[*n - 1] == '\r')) (*n)--;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int contains_ci(const char *p, size_t n, const char *needle) {
    size_t m = strlen(needle);
    for (size_t i = 0; i + m <= n; i++) {
        size_t j = 0;
        while (j < m && lower((unsigned char)p[i + j]) == needle[j]) j++;
        if (j == m) return 1;
    }
    return 0;
}

static int equals(const char *p, size_t n, const char *s) { return n == strlen(s) && memcmp(p, s, n) == 0; }

static int equals_ci(const char *p, size_t n, const char *s) {
    if (n != strlen(s)) return 0;
    for (size_t i = 0; i < n; i++)
        if (lower((unsigned char)p[i]) != lower((unsigned char)s[i])) return 0;
    return 1;
}

enum { SEC_NONE, SEC_KERNEL, SEC_NPXS, SEC_MAIN, SEC_OTHER };

static int section_of(const char *p, size_t n) {
    if (equals(p, n, "*KERNEL")) return SEC_KERNEL;
    if (equals_ci(p, n, "*NPXS10015")) return SEC_NPXS;
    if (equals(p, n, "*main")) return SEC_MAIN;
    return SEC_OTHER;
}

void tc_check(const char *cfg, size_t len, tc_status *st) {
    memset(st, 0, sizeof *st);
    size_t pos = 0;
    line_t l;
    int sec = SEC_NONE;
    while (next_line(cfg, len, &pos, &l)) {
        const char *p = l.p;
        size_t n = l.n;
        trim(&p, &n);
        if (!n || *p == '#') continue;
        if (*p == '*') {
            sec = section_of(p, n);
            if (sec == SEC_KERNEL) st->kernel_sections++;
            if (sec == SEC_NPXS) st->npxs_sections++;
            continue;
        }
        if (contains_ci(p, n, "vitaflux")) {
            if (sec == SEC_KERNEL && equals_ci(p, n, TC_KERNEL_LINE))
                st->kernel_ok = 1;
            else if (sec == SEC_NPXS && equals_ci(p, n, TC_SETTINGS_LINE))
                st->settings_ok = 1;
            else
                st->stray++;
        }
        if (contains_ci(p, n, "quickmenureborn")) {
            st->qmr = 1;
            if (sec == SEC_MAIN) st->qmr_section_ok = 1;
        }
        if (contains_ci(p, n, "vitabright") || contains_ci(p, n, "vitadisplaycalibration") ||
            contains_ci(p, n, "vdc.suprx"))
            st->conflicts++;
    }
}

typedef struct {
    char *o;
    size_t size, n;
    int overflow;
} sink;

static void put(sink *s, const char *p, size_t n) {
    if (s->n + n > s->size) {
        s->overflow = 1;
        return;
    }
    memcpy(s->o + s->n, p, n);
    s->n += n;
}

static void put_line(sink *s, const char *text, const char *eol) {
    put(s, text, strlen(text));
    put(s, eol, strlen(eol));
}

int tc_rewrite(const char *cfg, size_t len, int install, char *out, size_t out_size) {
    /* line ending used by the file */
    const char *eol = "\n";
    for (size_t i = 0; i + 1 < len; i++)
        if (cfg[i] == '\r' && cfg[i + 1] == '\n') {
            eol = "\r\n";
            break;
        }

    sink s = {out, out_size, 0, 0};
    int done_kernel = !install, done_npxs = !install;
    int sec = SEC_NONE;
    /* lines held back at the end of a section (blank lines and comments) so
     * our line goes right after the section's last plugin */
    size_t pend_start = 0, pend_len = 0;

    size_t pos = 0;
    line_t l;
    int ended_with_eol = len == 0 || cfg[len - 1] == '\n';
    while (next_line(cfg, len, &pos, &l)) {
        const char *p = l.p;
        size_t n = l.n;
        trim(&p, &n);
        int is_header = n && *p == '*';
        if (is_header) {
            /* closing the current section */
            if (sec == SEC_KERNEL && !done_kernel) put_line(&s, TC_KERNEL_LINE, eol), done_kernel = 1;
            if (sec == SEC_NPXS && !done_npxs) put_line(&s, TC_SETTINGS_LINE, eol), done_npxs = 1;
            if (pend_len) put(&s, cfg + pend_start, pend_len), pend_len = 0;
            sec = section_of(p, n);
            put(&s, l.p, l.full);
            continue;
        }
        if (n && *p != '#' && contains_ci(p, n, "vitaflux")) continue; /* drop old vitaflux lines */
        if (!n || *p == '#') {
            if (!pend_len) pend_start = (size_t)(l.p - cfg);
            pend_len = (size_t)(l.p - cfg) + l.full - pend_start;
            continue;
        }
        if (pend_len) put(&s, cfg + pend_start, pend_len), pend_len = 0;
        put(&s, l.p, l.full);
        /* a last line without line ending: add one before anything follows */
        if (l.full == l.n && pos >= len && !ended_with_eol) put(&s, eol, strlen(eol)), ended_with_eol = 1;
    }
    if (sec == SEC_KERNEL && !done_kernel) put_line(&s, TC_KERNEL_LINE, eol), done_kernel = 1;
    if (sec == SEC_NPXS && !done_npxs) put_line(&s, TC_SETTINGS_LINE, eol), done_npxs = 1;
    if (pend_len) put(&s, cfg + pend_start, pend_len);
    if (s.n && out[s.n - 1] != '\n' && (!done_kernel || !done_npxs)) put(&s, eol, strlen(eol));
    if (!done_kernel) {
        put_line(&s, "*KERNEL", eol);
        put_line(&s, TC_KERNEL_LINE, eol);
    }
    if (!done_npxs) {
        put_line(&s, "*NPXS10015", eol);
        put_line(&s, TC_SETTINGS_LINE, eol);
    }
    return s.overflow ? -1 : (int)s.n;
}
