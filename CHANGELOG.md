# Changelog

## 0.0.5

- Quick Menu: if QuickMenuReborn can't create the entries, vitaflux now logs
  which one failed and keeps running, so Settings and the schedule still tint
  the screen. Before, it stopped completely without a trace in the log.
- Quick Menu: the separator line is optional; on builds where its style isn't
  available it's skipped instead of taking the whole Quick Menu part down.
- Docs: QuickMenuReborn reads `ux0:QuickMenuReborn/` first when that folder
  exists; `vitaflux.suprx` must go there in that case.

## 0.0.4

- Settings plugin: the vitaflux page was missing from Sound & Display in
  0.0.3. A memory check added there rejected every Settings page; it's
  removed. The later hook placement from 0.0.3 (the 3.60 fix attempt) stays.

## 0.0.3

- Settings plugin: fix attempt for the Settings crash (C2-12828-1) on firmware 3.60.
  The page hook is now placed after Settings has started, as it already was
  on 3.65, and page data is checked to be valid memory before it's read.
- Settings plugin: if it's listed under the wrong section of `config.txt`
  (for example `*ALL`), it now unloads itself in every app except Settings
  instead of running there.
- Settings log: more detail around page loads, to pin down the PS Vita 1000
  Settings crash.

## 0.0.2

- **Tone** setting, five steps from mild to strong: **Natural** (the 0.0.1
  look), **Amber** (new default, phone-style, less yellow), **Sunset** (deep
  orange), **Ember** (red-orange), **Red** (darkroom). Colour temperature still
  sets how warm; tone sets which colour you land on. Change it from the new
  **Tone slider** in the Quick Menu, which blends smoothly between them, or
  pick a named tone in Settings.
- **Night backlight**: Normal, -20%, -35%, -50%, -65%. Lowers the PS Vita
  2000's LCD backlight below Sony's minimum while Night Light is on, for
  softer whites in the dark. It finds Sony's backlight table by its contents
  and writes only on an exact single match, only lowers it, never acts at
  boot, and restores Sony's original values when off. Models without an LCD
  driver report "unavailable".
- Update **all three files** together: the kernel module has a new function.
- Releases now attach the three plugin files individually as well as the zip.
- Diagnostics: `test_r` / `test_g` / `test_b` config keys; the log shows the
  colour gains sent.
- Settings plugin: no longer reserves ~160 KB of the Settings app's memory up
  front. It allocates only while building the vitaflux page, sized to fit.
- Settings crash guard: if Settings crashes early with vitaflux loaded, the
  next launch skips the vitaflux page so Settings opens normally (logged in
  `ux0:data/vitaflux_settings.log`; delete `ux0:data/vitaflux_settings.pending`
  to try again). Prompted by a report of Settings crashing (C2-12828-1) on a
  PS Vita 1000 with firmware 3.60.
- Builds correctly after cloning on Windows (line endings fixed).
- Settings file saves are atomic: written to a temp file, then renamed into
  place. A save caught halfway (by the other plugin, or by a power cut) can
  no longer turn Night Light off for a moment or reset your schedule.
- Turning Night Light off now also clears a screen layer that was tinted but
  inactive at that moment, once it becomes active again.
- Kernel: requests are handed to the worker with proper memory barriers;
  a failed Night backlight update no longer leaves the screen too dim;
  safer unload.
- Logs are capped: over 64 KB (Quick Menu) or 32 KB (Settings) at start, the
  log moves to `.old` and a fresh one begins.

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
