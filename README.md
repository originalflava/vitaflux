<p align="center">
  <img src="docs/vitaflux.png" width="420" alt="vitaflux: a PS Vita with a warm sunset on screen">
</p>

# vitaflux

**Night Light for the PS Vita**: a warm, f.lux / Android-style screen tint you
control from the Quick Menu, with 24/7 or scheduled modes in System Settings.

- **Quick Menu** (hold PS): on/off switch, a warmth slider (4000 K → 1900 K) and a
  tone slider that blends smoothly from Natural through Amber, Sunset and Ember to Red
- **Settings → Sound & Display → vitaflux**: mode, colour temperature,
  dimming, schedule and transition length
- **Always on (24/7)** or a **custom schedule** with gradual, f.lux-style
  warm-up and cool-down. Overnight windows like 21:00–07:00 work.
- Optional **dimming** that deepens as it gets warmer
- Comes back on by itself after a restart, with a crash guard
- Works on PS Vita 2000 (LCD) and PS Vita 1000 (OLED), firmware 3.60 and 3.65
- Smooth fades, colours from a real blackbody curve (the redshift/f.lux method)

> **Status: early version.** Tested on a **PS Vita 2000 (LCD)**, and by
> testers on the **PS Vita 1000 (OLED)** on firmware 3.60 and 3.65. Not
> supported on PS TV. Problems? Open an
> [issue](https://github.com/originalflava/vitaflux/issues/new/choose) with
> your logs from `ux0:data/`.

## Known issues

- **Night backlight only works on the PS Vita 2000.** It lowers the LCD
  backlight; the 1000's OLED screen has no backlight. On a 1000, use **Dim**
  instead.
- **PS Vita 1000, firmware 3.60:** opening Settings crashed (C2-12828-1) in
  0.0.1 and 0.0.2. Fixed in 0.0.4, confirmed by testers.

## Install

Requirements: HENkaku/Ensō with taiHEN, and
[QuickMenuReborn](https://github.com/Ibrahim778/QuickMenuReborn) **V2.5**.

**Easiest:** download `vitaflux_installer.vpk` from
[Releases](https://github.com/originalflava/vitaflux/releases), install it
with VitaShell, open it and press X, then reboot. It copies every file to
the folder taiHEN and QuickMenuReborn actually read, adds the lines to the
config.txt taiHEN actually uses (keeping a backup next to it as
`config.txt.vitaflux-backup`), removes copies in wrong places, and shows a
check of the whole setup. Opening it again any time shows that check; it is
also saved to `ux0:data/vitaflux_install.txt`, handy for bug reports.
Triangle uninstalls.

**Manual install:**

1. Download `vitaflux-x.y.z.zip` from [Releases](https://github.com/originalflava/vitaflux/releases).
2. Back up `ur0:tai/config.txt`. (If `ux0:tai/config.txt` exists, that file is
   the one taiHEN uses.)
3. Copy the files to the same paths on your Vita:

   | File | Goes to |
   |---|---|
   | `vitaflux.skprx` | `ur0:tai/` |
   | `vitaflux_settings.suprx` | `ur0:tai/` |
   | `vitaflux.suprx` | `ux0:QuickMenuReborn/` if that folder exists, otherwise `ur0:QuickMenuReborn/` |

4. Add the two `.skprx`/`.suprx` lines to `config.txt`, merging into your
   existing sections (never create a second `*KERNEL` or `*NPXS10015`):
   ```ini
   *KERNEL
   ur0:tai/vitaflux.skprx

   *NPXS10015
   ur0:tai/vitaflux_settings.suprx
   ```
   `vitaflux.suprx` is loaded by QuickMenuReborn. Don't list it in `config.txt`.
5. Reboot.

**Don't combine with** other plugins that change screen colours, such as
VitaBrightEX's filter or VitaDisplayCalibration's colour profiles.

### Troubleshooting

First, open the vitaflux installer: its check screen shows exactly which
part is missing or in the wrong place.

**The vitaflux page is in Settings, but the screen doesn't change and
there's nothing in the Quick Menu.** The Settings page is only one of the
three parts. The other two aren't loading:

- `ur0:tai/vitaflux.skprx` must be listed under `*KERNEL` in the config.txt
  taiHEN actually uses (`ux0:tai/config.txt` if it exists, otherwise
  `ur0:tai/config.txt`). Without it, nothing can change the screen colours.
- `vitaflux.suprx` must be in the folder QuickMenuReborn actually reads:
  **`ux0:QuickMenuReborn/` if that folder exists**, and only otherwise
  `ur0:QuickMenuReborn/`. QuickMenuReborn checks ux0 first and then ignores
  the ur0 folder completely. It must not be in `ur0:tai/` or listed in
  config.txt. If `ux0:data/vitaflux.log` never appears after opening the
  Quick Menu, this is almost always the reason.
- QuickMenuReborn **V2.5** must be installed and working: holding PS should
  show its extra Quick Menu entries.
- Do a full **reboot** (not just "Refresh taiHEN"). Kernel plugins only load
  at boot.

`ux0:data/vitaflux.log` tells you which part is missing: no file at all
means the Quick Menu part never loaded; `kernel status` lines ending in
`04`/`05` mean the kernel part isn't working.

**Settings crashes after installing.** Remove the `vitaflux_settings.suprx`
line, reboot, and open an issue with `ux0:data/vitaflux_settings.log`. The
Quick Menu part keeps working without it.

### Uninstall / recovery

Untick the switch to restore the original colours immediately. To remove
vitaflux, delete its lines from `config.txt` and its three files, then reboot.
If the Vita won't boot, hold **L** while powering on to skip all plugins.

## Settings

| Setting | Options |
|---|---|
| Night Light | on / off (same switch as the Quick Menu) |
| Mode | Always on (24/7) · Custom schedule |
| Colour temperature | 4000 K … 1900 K, default 2700 K |
| Tone | Natural (f.lux) · Amber (default, phone-style) · Sunset (deep orange) · Ember (red-orange) · Red (darkroom) |
| Night backlight | Normal (default) · −20 · −35 · −50 · −65 % (lowers the LCD backlight below Sony's minimum; PS Vita 2000) |
| Dim as it gets warmer | Off (default) · 5 · 10 · 15 · 25 · 40 % |
| Turn on at / Turn off at | 15-minute steps |
| Transition | Instant … 1.5 hours |
| Restore after restart | on / off |

Stored in `ux0:data/vitaflux.cfg`. A few extra keys can be edited by hand:
`least_kelvin`/`most_kelvin` (slider ends), `fade_ms`, `reapply_ms` and
`boot_delay_ms`.

| Temperature | Red / Green / Blue |
|---|---|
| 4000 K | 100 / 85 / 65 % |
| 2700 K | 100 / 70 / 35 % |
| 1900 K | 100 / 54 / 0 % (candle) |

## How it works

Three small modules:

| Module | Runs in | Role |
|---|---|---|
| `vitaflux.skprx` | kernel | scales the red/green/blue gains of the display's colour matrix; nothing else |
| `vitaflux.suprx` | SceShell (via QuickMenuReborn) | UI, schedule, fades, dimming; tells the kernel what gains to use |
| `vitaflux_settings.suprx` | Settings app | adds the vitaflux page to Sound & Display |

The kernel module does nothing at boot. It touches only 3 registers per
display plane, only at vblank, only after checking they hold the system's
normal values, and it restores them exactly when switched off. There are no
hooks and no code patches in the kernel. See [docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md).

## Building

You need [VitaSDK](https://vitasdk.org). The easiest way is Docker:

```sh
docker run --rm -it -v "$PWD:/work" -w /work vitasdk/vitasdk sh
# inside the container:
command -v cmake >/dev/null || apk add --no-cache cmake make
sh scripts/build.sh      # -> out/vitaflux.skprx, out/vitaflux.suprx, out/vitaflux_settings.suprx
sh scripts/package.sh    # -> dist/vitaflux-<version>.zip
```

`build.sh` refuses to output a kernel module containing any FPU/NEON
instruction: kernel code that touches the FPU at boot crashes the Vita.

Tests run on any Linux/macOS host with gcc:

```sh
sh tests/run_tests.sh                                         # logic, schedule, colours, Settings layout
VITA_HEADERS=/path/to/vita-headers/include sh tests/run_tests.sh   # + kernel module simulation
```

GitHub Actions builds and tests every push. Pushing a `v*` tag publishes a
release with the zip attached.

### Debugging

`ux0:data/vitaflux.log` (Quick Menu plugin) and `ux0:data/vitaflux_settings.log`
(Settings plugin); older entries move to `….log.old` once a log grows past
64 KB / 32 KB. Kernel status codes in the log: `0x0001xx01` tint on,
`…02` original colours, `…03` waiting for the screen (asleep/HDMI), `…04`
refused (the colour matrix didn't look as expected; nothing was changed).

## Credits

- [QuickMenuReborn](https://github.com/Ibrahim778/QuickMenuReborn) by Muhammad
  Ibrahim (MIT). Its V2.5 header and VitaSDK stub are bundled in `sdk/`.
- [taiHEN](https://github.com/yifanlu/taiHEN) by Yifan Lu (MIT). A copy of
  `taihen.h` is in `tests/mock/` for host builds.
- [VitaSDK](https://vitasdk.org) and [vita-headers](https://github.com/vitasdk/vita-headers).
- The Settings page uses the same registry/layout hooks as HENkaku's own settings page.
- [VitaDisplayCalibration](https://github.com/robin994/VitaDisplayCalibration):
  its hardware-tested work established the IFTU colour-matrix register layout
  used here. No code was copied.
- Colour approach after [redshift](https://github.com/jonls/redshift) and f.lux.

## License

[MIT](LICENSE). Bundled third-party files keep their own MIT licences
(`sdk/LICENSE.QuickMenuReborn`, `tests/mock/LICENSE.taiHEN`).

This is homebrew that writes to display hardware registers. It's designed to
be conservative, but use it at your own risk.
