# How vitaflux works

## Overview

```
 Quick Menu (SceShell)                     Settings app (NPXS10015)
 ┌───────────────────────────┐            ┌───────────────────────────┐
 │ vitaflux.suprx            │  ux0:data/ │ vitaflux_settings.suprx   │
 │ switch, slider, schedule, │◄─vitaflux─►│ page in Sound & Display   │
 │ fades, dimming            │   .cfg     │ (registry + layout hooks) │
 └─────────────┬─────────────┘            └───────────────────────────┘
               │ vitafluxSetGains(r, g, b)   (syscall, permille)
 ┌─────────────▼─────────────┐
 │ vitaflux.skprx  (kernel)  │  scales the IFTU colour-matrix diagonal
 └───────────────────────────┘
```

## Kernel module (`src/kernel.c`)

The display's IFTU block converts every pixel through a 3×3 colour matrix.
On the handheld screen that matrix is normally diagonal: one gain per
channel. vitaflux scales those three gains.

**Registers.** IFTU is at physical `0xE5020000`, with planes `0x1000` apart.
For plane *p*:

| Offset | Meaning |
|---|---|
| `p·0x1000 + 0x100` | `1` while the plane's colour conversion is active |
| `p·0x1000 + 0x130` | 2 offset registers, then the 3×3 matrix (row-major, row 0 = red), then 4 clamp registers |
| `0x2000` bit 0 | IFTU enabled |

Matrix entries are 12-bit two's complement: 512 = 1.0.

**Rules.**
- `module_start` creates a semaphore and an idle worker thread. That's all.
- Requests arrive through `vitafluxSetGains(r, g, b)` (0–1000 per channel;
  the brightest channel must be ≥ 300). The syscall only stores the request.
  The worker applies it.
- The worker writes only while the handheld screen is the primary display,
  waits for a vblank, and checks that the off-diagonal entries are 0 and the
  diagonal is between 0.5 and 1.5. Otherwise it refuses and writes nothing
  (status 4).
- It writes only matrix entries 0, 4 and 8. Offsets, clamps and enable bits
  are never written.
- The baseline (the system's own values) is captured on first use, per
  channel. If the system rewrites a channel (e.g. after resume), that new
  value becomes the channel's baseline. The other channels keep theirs, so
  tints never compound.
- `1000, 1000, 1000` restores the baseline exactly. Unloading does too.
- Built with `-mgeneral-regs-only`: no FPU/NEON code. `scripts/build.sh`
  checks the binary.

`vitafluxGetStatus()` returns `status | flags | (api_version << 16)`. Status:
1 on, 2 off, 3 deferred, 4 refused, 5 mapping error. Flags: `0x100` tinted,
`0x200` request pending.

### Night backlight

`SceLcd` maps every brightness setting to one of 17 backlight levels
(`0x1F`…`0xFF`) stored in its text segment (FW 3.65: offset `0x1B48`).
`0x1F` is why the PS Vita 2000 never gets very dim. `vitafluxSetBacklight`:

- resolves SceLcd at runtime (no import, so the module still loads on OLED
  units), searches its text for **exactly one** run of 17 strictly rising
  bytes from `0x1F` to `0xFF`, and checks each page is mapped before reading.
  Anything else means nothing is written (status `VF_BL_NOT_FOUND`);
- writes a scaled copy with `taiInjectDataForKernel`: only ever lower than
  Sony's, never below 4, still rising. It then re-sends the current
  brightness so it takes effect;
- releases the injection (Sony's exact bytes) at 100% and on unload.

It runs only on request, never at boot.

## Quick Menu plugin (`src/vitaflux.c`)

A QuickMenuReborn V2.5 frontend with a checkbox, a slider and two labels.
Callbacks only update the config and wake a worker thread. The worker:

1. Waits `boot_delay_ms` (15 s) after SceShell starts before any kernel call.
2. Each loop: reloads the config if Settings changed it, works out the
   "night level" for the current time (0–1000: always max in 24/7 mode,
   ramped at both ends of a schedule), turns that into a temperature and dim
   level, fades there over `fade_ms`, and converts to gains with the blackbody
   table (`src/nl_blackbody.h`).
3. While tinted, re-sends every `reapply_ms` (5 s) so a matrix reset by
   sleep/resume is fixed within seconds.

**Boot crash guard:** `ux0:data/vitaflux.pending` is written right before the
first boot-time tint and removed once it has survived. If it's still there on
the next start, "Restore after restart" is turned off.

## Settings plugin (`src/settings.c`)

The same technique HENkaku's settings page uses, with every hook matched by NID:

1. Hook SceSettings' imports of `sceKernelLoadStartModule` /
   `sceKernelStopUnloadModule` to see `system_settings_core.suprx` load.
2. When it loads, hook the core's imports of `sceRegMgrGetKeyInt`,
   `sceRegMgrSetKeyInt` and `sceRegMgrGetKeysInfo`. Keys under
   `/CONFIG/VITAFLUX` are answered from `ux0:data/vitaflux.cfg`. Everything else
   passes straight through, so the real registry is never touched.
3. Hook SceSettings' PAF XML layout loader. That import is only resolved
   after PAF loads (taiHEN returns `0x9001000A` before then), so the hook is
   retried after each module load. The vitaflux page
   (`src/settings_menu.h`, generated by `tools/gen_settings_xml.py`) is
   inserted at the top of the Sound & Display page.

The Settings app can't reliably reach `ur0:data`, which is why the shared
config and logs live on `ux0:data`.

## Colour

`tools/gen_cct.py` integrates Planck's law against the CIE 1931 colour
matching functions, converts to linear sRGB, normalises to 6500 K, and
sRGB-encodes the result (the matrix scales encoded values). Dimming
multiplies all three channels by `1 − dim × warmth`, where warmth is 0 at
6500 K and 1 at the warm end of the slider.
