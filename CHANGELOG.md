# Changelog

## 0.0.3

- **Night backlight** (Settings > Sound & Display > vitaflux): Normal, -20%,
  -35%, -50%, -65%. Lowers the PS Vita 2000's LCD backlight below Sony's
  minimum while Night Light is on, for less piercing whites in the dark.
  The kernel module finds Sony's backlight table by content (exactly one match
  or nothing is written), only ever lowers it, applies it only on request
  (never at boot), and restores Sony's exact bytes when off. On models
  without SceLcd it reports "unavailable" and does nothing.
- Update **all three files** together (the kernel module has a new syscall).
- Diagnostics: `test_r` / `test_g` / `test_b` config keys; the log shows the
  gains sent.

## 0.0.2

- New **Tone** setting (Settings > Sound & Display > vitaflux):
  **Amber** (new default, phone-style, cuts more green so it looks less yellow),
  **Sunset** (deep orange), **Natural** (the 0.0.1 f.lux/blackbody look).
- Release now also attaches the three plugin files individually.

## 0.0.1

First public release (early test version).

- Own kernel module (`vitaflux.skprx`): scales the display colour matrix's
  RGB gains. No hooks, nothing at boot, exact restore. No VitaBrightEX needed.
- Quick Menu (QuickMenuReborn V2.5): on/off switch and warmth slider (4000–1900 K).
- Settings → Sound & Display → vitaflux: Always on (24/7) or custom schedule,
  transition length, colour temperature, dimming, restore after restart.
- Blackbody colour table (Planck × CIE 1931 → sRGB), smooth fades,
  re-apply after sleep/resume, boot crash guard.
- Config and logs in `ux0:data/`.
