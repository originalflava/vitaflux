#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "nl_core.h"
#include "nl_layout.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void) {
    nl_config c; nl_config_default(&c);
    /* defaults & sanitize */
    CHECK(c.enabled == 0 && c.kelvin == 2700 && c.least_kelvin == 4000 && c.most_kelvin == 1900 && c.dim == 0 && c.rev == NL_CFG_REV);
    /* migration of a v1 config (no rev=): warmer range, dimming off, yellow 3400 K -> 2700 K */
    { nl_config m; nl_config_default(&m); m.rev = 0;
      nl_config_parse(&m, "enabled=1\nmode=1\nkelvin=3400\nleast_kelvin=4500\nmost_kelvin=2500\ndim=250\non_min=1320\n");
      nl_config_migrate(&m);
      CHECK(m.rev == NL_CFG_REV && m.enabled == 1 && m.mode == 1 && m.on_min == 1320 && m.kelvin == 2700 &&
            m.least_kelvin == 4000 && m.most_kelvin == 1900 && m.dim == 0);
      nl_config_default(&m); m.rev = 0; nl_config_parse(&m, "kelvin=2800\ndim=100\n"); nl_config_migrate(&m);
      CHECK(m.kelvin == 2800 && m.dim == 0);
      nl_config_default(&m); m.rev = 0; nl_config_parse(&m, "rev=2\nkelvin=3600\ndim=100\n"); nl_config_migrate(&m);
      CHECK(m.kelvin == 3600 && m.dim == 100); }
    /* the rest of these tests use the v1 range */
    c.kelvin = 3400; c.least_kelvin = 4500; c.most_kelvin = 2500; c.dim = 250;
    /* slider mapping */
    CHECK(nl_steps_to_kelvin(&c, 0) == 4500);
    CHECK(nl_steps_to_kelvin(&c, 1000) == 2500);
    CHECK(nl_steps_to_kelvin(&c, 500) == 3500);
    CHECK(nl_steps_to_kelvin(&c, -5) == 4500 && nl_steps_to_kelvin(&c, 5000) == 2500);
    for (int k = 2500; k <= 4500; k += 7) {
        int s = nl_kelvin_to_steps(&c, k);
        int back = nl_steps_to_kelvin(&c, s);
        CHECK(back >= k - 2 && back <= k + 2);
    }
    CHECK(nl_raw_to_steps(50.0f, 100.0f) == 500 && nl_raw_to_steps(0.5f, 1.0f) == 500);
    CHECK(nl_raw_to_steps(100.0f, 100.0f) == 1000 && nl_raw_to_steps(250.0f, 100.0f) == 1000);
    CHECK(nl_raw_to_steps(-3.0f, 100.0f) == 0 && nl_raw_to_steps(0.0f/0.0f, 100.0f) == 0);
    CHECK(nl_raw_to_steps(5.0f, 0.0f) == 0);
    c.enabled = 1;
    /* fade */
    CHECK(nl_fade(6500, 3400, 0, 400000) == 6500);
    CHECK(nl_fade(6500, 3400, 200000, 400000) == 4950);
    CHECK(nl_fade(6500, 3400, 400000, 400000) == 3400 && nl_fade(6500, 3400, 999999, 400000) == 3400);
    CHECK(nl_fade(3000, 3400, 5, 0) == 3400);
    /* config round trip */
    char buf[512];
    c.kelvin = 2800; c.fade_ms = 250; c.apply_at_boot = 0;
    int n = nl_config_format(&c, buf, sizeof buf);
    CHECK(n > 0 && (size_t)n == strlen(buf));
    nl_config d; nl_config_default(&d); nl_config_parse(&d, buf);
    CHECK(memcmp(&c, &d, sizeof c) == 0);
    CHECK(nl_config_format(&c, buf, 20) == -1 && strlen(buf) < 20);
    /* hostile config */
    nl_config_default(&d);
    nl_config_parse(&d, "kelvin=99999\nleast_kelvin=200\nmost_kelvin=9000\nfade_ms=-4\nreapply_ms=5\nenabled=7\njunk\n#x=1\nboot_delay_ms=abc\r\n");
    CHECK(d.least_kelvin >= 1100 && d.most_kelvin < d.least_kelvin && d.kelvin <= d.least_kelvin && d.kelvin >= d.most_kelvin);
    CHECK(d.fade_ms == 0 && d.reapply_ms == 1000 && d.enabled == 1 && d.boot_delay_ms == 15000);
    nl_config_default(&d); nl_config_parse(&d, "mode=7\ndim=5000\non_min=-3\noff_min=99999\ntransition_min=900");
    CHECK(d.mode == NL_MODE_ALWAYS && d.dim == NL_DIM_MAX && d.on_min == 0 && d.off_min == 1439 && d.transition_min == 180);
    nl_config_default(&d); nl_config_parse(&d, "kelvin = 3000\r\nenabled =1"); CHECK(d.kelvin == 3000 && d.enabled == 1);
    nl_config_default(&d); nl_config_parse(&d, "kelvin=12345678901"); CHECK(d.kelvin == 2700);
    /* labels */
    nl_label_title(&c, buf, sizeof buf); CHECK(strcmp(buf, "vitaflux: On") == 0);
    nl_label_detail(&c, 0, buf, sizeof buf); CHECK(strcmp(buf, "Intensity  2800 K, dims 25%") == 0);
    c.enabled = 0; nl_label_detail(&c, 0, buf, 12); CHECK(strlen(buf) == 11);

    /* diagnostics keys: off by default, -1 or 0..1000 */
    { nl_config t; nl_config_default(&t); CHECK(t.test_r == -1 && t.test_g == -1 && t.test_b == -1);
      nl_config_parse(&t, "test_r=1000\ntest_g=0\ntest_b=5000\n"); CHECK(t.test_r == 1000 && t.test_g == 0 && t.test_b == 1000);
      nl_config_parse(&t, "test_r=-7\n"); CHECK(t.test_r == -1); }
    /* night backlight: off by default, scales with level, 50-permille steps, floor 350 */
    { nl_config b; nl_config_default(&b); CHECK(b.backlight == 1000 && nl_backlight(&b, 1000) == 1000);
      b.backlight = 500; CHECK(nl_backlight(&b, 0) == 1000 && nl_backlight(&b, 1000) == 500 && nl_backlight(&b, 500) == 750);
      CHECK(nl_backlight(&b, 333) % 50 == 0);
      nl_config_parse(&b, "backlight=100\n"); CHECK(b.backlight == 350 && nl_backlight(&b, 1000) == 350);
      nl_config_parse(&b, "backlight=5000\n"); CHECK(b.backlight == 1000); }
    /* key access (Settings bridge) */
    { nl_config e; nl_config_default(&e); int v;
      CHECK(nl_config_get(&e, "dim", &v) == 0 && v == 0);
      CHECK(nl_config_set(&e, "mode", 1) == 0 && e.mode == 1);
      CHECK(nl_config_set(&e, "kelvin", 100) == 0 && e.kelvin == e.most_kelvin);
      CHECK(nl_config_set(&e, "nope", 1) == -1 && nl_config_get(&e, "nope", &v) == -1);
      CHECK(nl_kv_get("# x\napplied=1\nbase_cct=6400\n", "base_cct", &v) == 0 && v == 6400);
      CHECK(nl_kv_get("applied=1", "base_cct", &v) == -1); }

    /* levels: always / off / schedule incl. midnight wrap and ramps */
    { nl_config e; nl_config_default(&e); e.enabled = 1;
      CHECK(nl_level(&e, 12 * 3600) == NL_LEVEL_MAX);          /* 24/7 */
      e.enabled = 0; CHECK(nl_level(&e, 23 * 3600) == 0);
      e.enabled = 1; e.mode = NL_MODE_SCHEDULE; e.on_min = 21 * 60; e.off_min = 7 * 60; e.transition_min = 30;
      CHECK(nl_level(&e, 12 * 3600) == 0);
      CHECK(nl_level(&e, 21 * 3600) == 0);
      CHECK(nl_level(&e, 21 * 3600 + 900) == 500);              /* half way up */
      CHECK(nl_level(&e, 21 * 3600 + 1800) == NL_LEVEL_MAX);
      CHECK(nl_level(&e, 2 * 3600) == NL_LEVEL_MAX);             /* after midnight */
      CHECK(nl_level(&e, 6 * 3600 + 45 * 60) == 500);            /* half way down */
      CHECK(nl_level(&e, 7 * 3600) == 0);
      int prev = -1, mono = 1;                                   /* ramp up is monotonic */
      for (int t = 21 * 3600; t <= 21 * 3600 + 1800; t++) { int l = nl_level(&e, t); if (l < prev) mono = 0; prev = l; }
      CHECK(mono);
      for (int t = 0; t < NL_DAY_SEC; t += 7) { int l = nl_level(&e, t); CHECK(l >= 0 && l <= NL_LEVEL_MAX); }
      e.transition_min = 0; CHECK(nl_level(&e, 21 * 3600) == NL_LEVEL_MAX && nl_level(&e, 7 * 3600 - 1) == NL_LEVEL_MAX);
      e.on_min = e.off_min = 600; CHECK(nl_level(&e, 0) == NL_LEVEL_MAX);   /* same time: all day */
      e.on_min = 600; e.off_min = 620; e.transition_min = 60;               /* ramp longer than window */
      CHECK(nl_level(&e, 600 * 60 + 600) == NL_LEVEL_MAX && nl_level(&e, 620 * 60) == 0);
      /* next change */
      e.on_min = 21 * 60; e.off_min = 7 * 60; e.transition_min = 30;
      CHECK(nl_level_next_change(&e, 20 * 3600, 60) == 60);
      CHECK(nl_level_next_change(&e, 21 * 3600 - 10, 60) == 10);
      CHECK(nl_level_next_change(&e, 21 * 3600 + 5, 60) == 1);
      CHECK(nl_level_next_change(&e, 3 * 3600, 99999) == 3 * 3600 + 30 * 60);
      e.mode = NL_MODE_ALWAYS; CHECK(nl_level_next_change(&e, 0, 60) == 60); }

    /* effective state + dimming */
    { nl_config e; nl_config_default(&e); e.least_kelvin = 4500; e.most_kelvin = 2500; e.kelvin = 2500; e.dim = 400;
      nl_state s = nl_effective(&e, 6500, NL_LEVEL_MAX); CHECK(s.kelvin == 2500 && s.dim == 400);
      s = nl_effective(&e, 6500, 0); CHECK(s.kelvin == 6500 && s.dim == 0);
      s = nl_effective(&e, 6500, 500); CHECK(s.kelvin == 4500 && s.dim == 200);
      e.kelvin = 4500; s = nl_effective(&e, 6500, NL_LEVEL_MAX); CHECK(s.kelvin == 4500 && s.dim == 200);
      e.dim = 0; s = nl_effective(&e, 6500, NL_LEVEL_MAX); CHECK(s.dim == 0);
      e.dim = 400; s = nl_effective(&e, 2000, NL_LEVEL_MAX); CHECK(s.dim == 0);  /* baseline already warmer */
      int pk = 99999, pd = -1, ok = 1;
      for (int l = 0; l <= NL_LEVEL_MAX; l++) { s = nl_effective(&e, 6500, l); if (s.kelvin > pk || s.dim < pd) ok = 0; pk = s.kelvin; pd = s.dim; }
      CHECK(ok); }

    /* labels with schedule */
    { nl_config e; nl_config_default(&e); e.enabled = 1; e.mode = NL_MODE_SCHEDULE; e.on_min = 22 * 60 + 15; e.off_min = 6 * 60;
      nl_label_title(&e, buf, sizeof buf); CHECK(strcmp(buf, "vitaflux: 22:15-06:00") == 0);
      nl_label_detail(&e, 5100, buf, sizeof buf); CHECK(strstr(buf, "(now 5100 K)") != NULL && strstr(buf, "dims") == NULL); }

    /* Settings layout injection */
    { static const char sound[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<system_settings version=\"1.0\" plugin=\"sound_settings_plugin\">\n"
        "  <setting_list id=\"sound_settings\" title=\"msg_sound\">\n"
        "    <toggle_switch id=\"mute\" key=\"/CONFIG/SOUND/mute\" title=\"a > b\"/>\n"
        "  </setting_list>\n</system_settings>\n\0\0";
      static const char frag[] = "<setting_list id=\"vitaflux_settings\" title=\"Night Light\"></setting_list>";
      static char out[4096];
      size_t n = nl_layout_inject(sound, sizeof sound - 1, frag, sizeof frag - 1, "vitaflux_settings", out, sizeof out);
      CHECK(n == strlen(sound) + strlen(frag) && strlen(out) == n);
      const char *at = strstr(out, frag), *list = strstr(out, "id=\"sound_settings\"");
      CHECK(at && list && at > list && strstr(at, "<toggle_switch id=\"mute\"") != NULL);
      CHECK(at[-1] == '>');
      static char again[4096];
      CHECK(nl_layout_inject(out, n, frag, sizeof frag - 1, "vitaflux_settings", again, sizeof again) == 0);
      CHECK(nl_layout_inject(sound, sizeof sound - 1, frag, sizeof frag - 1, "vitaflux_settings", out, 64) == 0);
      static const char other[] = "<system_settings plugin=\"display_settings_plugin\"><setting_list id=\"x\"></setting_list></system_settings>";
      CHECK(nl_layout_inject(other, sizeof other - 1, frag, sizeof frag - 1, "vitaflux_settings", out, sizeof out) == 0);
      static const char selfclose[] = "<system_settings plugin='sound_settings_plugin'><setting_list id='sound_settings'/></system_settings>";
      CHECK(nl_layout_inject(selfclose, sizeof selfclose - 1, frag, sizeof frag - 1, "vitaflux_settings", out, sizeof out) == 0);
      static const char single[] = "<system_settings plugin='sound_settings_plugin'><setting_list id='sound_settings'></setting_list></system_settings>";
      CHECK(nl_layout_inject(single, sizeof single - 1, frag, sizeof frag - 1, "vitaflux_settings", out, sizeof out) > 0);
      CHECK(nl_layout_inject(frag, 5, frag, 0, "x", out, sizeof out) == 0); }

    /* colour gains sent to vitaflux.skprx */
    { int g[3], p[3] = {0, 0, 0};
      nl_gains(6500, 0, g); CHECK(g[0] == 1000 && g[1] == 1000 && g[2] == 1000);
      nl_gains(9000, 0, g); CHECK(g[0] == 1000 && g[1] == 1000 && g[2] == 1000);   /* clamps to neutral */
      nl_gains(3400, 0, g); CHECK(g[0] == 1000 && g[1] == 793 && g[2] == 527);
      nl_gains(3450, 0, g); CHECK(g[1] > 793 && g[1] < 804 && g[2] > 527 && g[2] < 549);
      nl_gains(3400, 250, g); CHECK(g[0] == 750 && g[1] == 594 && g[2] == 395);
      nl_gains(500, 0, g); CHECK(g[0] == 1000 && g[2] == 0);                        /* clamps to 1000 K */
      for (int k = 1000; k <= 6500; k++) {                                          /* monotonic, in range */
          nl_gains(k, 0, g);
          CHECK(g[0] == 1000 && g[1] >= p[1] && g[2] >= p[2] && g[1] <= 1000 && g[2] <= 1000);
          memcpy(p, g, sizeof g);
      }
      /* tones: natural == nl_gains; amber/sunset cut green (and blue) further, red unchanged */
      { int n[3], am[3], su[3];
        for (int k = 1000; k <= 6500; k += 50) {
          nl_gains_tone(k, 0, NL_TONE_NATURAL, n); nl_gains(k, 0, g);
          CHECK(n[0] == g[0] && n[1] == g[1] && n[2] == g[2]);
          nl_gains_tone(k, 0, NL_TONE_AMBER, am); nl_gains_tone(k, 0, NL_TONE_SUNSET, su);
          CHECK(am[0] == 1000 && su[0] == 1000 && am[1] <= n[1] && su[1] <= am[1] && am[2] == n[2] && su[2] <= n[2]);
        }
        nl_gains_tone(6500, 0, NL_TONE_SUNSET, su); CHECK(su[0] == 1000 && su[1] == 1000 && su[2] == 1000);
        nl_gains_tone(2700, 0, NL_TONE_AMBER, am); CHECK(am[1] >= 580 && am[1] <= 600 && am[2] == n[2] - n[2] + am[2]);
        for (int k = 1000; k <= 6500; k += 50) {          /* each tone at least as strong as the one before */
          int prev[3]; nl_gains_tone(k, 0, 0, prev);
          for (int t = 1; t <= NL_TONE_RED; t++) { nl_gains_tone(k, 0, t, g);
            CHECK(g[0] == 1000 && g[1] <= prev[1] && g[2] <= prev[2]); memcpy(prev, g, sizeof g); } }
        for (int t = 0; t <= NL_TONE_RED; t++) { nl_gains_tone(6500, 0, t, g); CHECK(g[0] == 1000 && g[1] == 1000 && g[2] == 1000); }
        nl_gains_tone(2700, 0, NL_TONE_RED, g); CHECK(g[1] < 250 && g[2] < 60);
        { nl_config c; nl_config_default(&c); c.tone = 250; nl_config_sanitize(&c); CHECK(c.tone == 250);
          c.tone = 900; nl_config_sanitize(&c); CHECK(c.tone == NL_TONE_RED); }
        for (int t = 0; t <= NL_TONE_RED; t++) {         /* tone slider round trip, both scales, no snapping */
          CHECK(nl_raw_to_tone(nl_tone_to_raw(t, 100.0f), 100.0f) == t);
          CHECK(nl_raw_to_tone(nl_tone_to_raw(t, 1.0f), 1.0f) == t); }
        CHECK(nl_raw_to_tone(-5.0f, 100.0f) == 0 && nl_raw_to_tone(500.0f, 100.0f) == NL_TONE_RED);
        CHECK(nl_raw_to_tone(37.5f, 100.0f) == 150 && nl_raw_to_tone(0.0f/0.0f, 100.0f) == 0);
        { int a[3], b[3]; nl_gains_tone(2700, 0, 150, g); nl_gains_tone(2700, 0, 100, a); nl_gains_tone(2700, 0, 200, b);
          CHECK(g[1] < a[1] && g[1] > b[1] && g[2] <= a[2] && g[2] >= b[2]); }       /* in-between blends */
        { nl_config c; nl_config_default(&c); c.rev = 2; c.tone = 2; nl_config_migrate(&c); CHECK(c.tone == NL_TONE_SUNSET);
          c.rev = 2; c.tone = 0; nl_config_migrate(&c); CHECK(c.tone == 0);
          c.tone = 250; nl_config_migrate(&c); CHECK(c.tone == 250); }
        { nl_config c; nl_config_default(&c); char lb[32]; nl_label_tone(&c, lb, sizeof lb); CHECK(strcmp(lb, "Tone  Amber") == 0);
          c.tone = 400; nl_label_tone(&c, lb, sizeof lb); CHECK(strcmp(lb, "Tone  Red") == 0);
          c.tone = 260; nl_label_tone(&c, lb, sizeof lb); CHECK(strcmp(lb, "Tone  Ember") == 0); }
        printf("\n  K     natural        amber          sunset\n");
        int tk[] = {2200, 2700, 3200, 4000};
        for (unsigned i = 0; i < 4; i++) { nl_gains_tone(tk[i],0,0,n); nl_gains_tone(tk[i],0,100,am); nl_gains_tone(tk[i],0,200,su);
          printf("%5d  %4d %4d %4d  %4d %4d %4d  %4d %4d %4d\n", tk[i], n[0],n[1],n[2], am[0],am[1],am[2], su[0],su[1],su[2]); }
        for (int t = 0; t <= NL_TONE_RED; t += 25) for (int k = 1900; k <= 4500; k += 50) for (int d = 0; d <= NL_DIM_MAX; d += 50) {
          nl_gains_tone(k, d, t, g); int mx = g[0] > g[1] ? (g[0] > g[2] ? g[0] : g[2]) : (g[1] > g[2] ? g[1] : g[2]);
          CHECK(g[0] >= 0 && g[1] >= 0 && g[2] >= 0 && mx >= 300 && mx <= 1000); } }
      /* everything the UI can produce passes the kernel's own validation */
      for (int k = 1900; k <= 4500; k += 50) for (int d = 0; d <= NL_DIM_MAX; d += 50) {
          nl_gains(k, d, g); int mx = g[0] > g[1] ? (g[0] > g[2] ? g[0] : g[2]) : (g[1] > g[2] ? g[1] : g[2]);
          CHECK(g[0] >= 0 && g[1] >= 0 && g[2] >= 0 && mx >= 300 && mx <= 1000);
      }
      printf("\n  K     R/G/B gains (dim 0)\n");
      int ts[] = {1900, 2200, 2500, 2700, 3000, 3400, 4000, 6500};
      for (unsigned i = 0; i < sizeof ts / sizeof ts[0]; i++) { nl_gains(ts[i], 0, g); printf("%5d  %4d %4d %4d\n", ts[i], g[0], g[1], g[2]); } }

    printf("\n%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
