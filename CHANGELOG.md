# Changelog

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
