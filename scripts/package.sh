#!/bin/sh
# Usage: scripts/package.sh   (after scripts/build.sh)
# Makes dist/vitaflux-<version>.zip laid out like the Vita's storage.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VER=$(cat "$ROOT/VERSION")
OUT="$ROOT/out"
for f in vitaflux.skprx vitaflux.suprx vitaflux_settings.suprx; do
  [ -f "$OUT/$f" ] || { echo "missing out/$f: run scripts/build.sh first" >&2; exit 1; }
done

STAGE="$ROOT/dist/vitaflux-$VER"
rm -rf "$STAGE" "$STAGE.zip"
mkdir -p "$STAGE/ur0/tai" "$STAGE/ur0/QuickMenuReborn"
cp "$OUT/vitaflux.skprx" "$OUT/vitaflux_settings.suprx" "$STAGE/ur0/tai/"
cp "$OUT/vitaflux.suprx" "$STAGE/ur0/QuickMenuReborn/"
cp "$ROOT/LICENSE" "$STAGE/"
[ -f "$OUT/vitaflux_installer.vpk" ] && cp "$OUT/vitaflux_installer.vpk" "$STAGE/"

cat > "$STAGE/INSTALL.txt" <<TXT
vitaflux $VER - Night Light for PS Vita
Tested on PS Vita 2000 (LCD) only. UNTESTED on PS Vita 1000 (OLED) - use at your own risk.

Requires: HENkaku/Enso + taiHEN, QuickMenuReborn V2.5 installed.
Do NOT run VitaBrightEX or VitaDisplayCalibration colour profiles at the same time.

EASIEST: install vitaflux_installer.vpk with VitaShell, open it, press X, then
reboot. It puts every file in the right place, edits the right config.txt
(backup kept) and checks the whole setup. Manual steps below if you prefer.

1. Back up ur0:tai/config.txt (if ux0:tai/config.txt exists, that is the active one).
2. Copy the files from the ur0 folder of this zip to the same places on the Vita:
     ur0:tai/vitaflux.skprx
     ur0:tai/vitaflux_settings.suprx
     ur0:QuickMenuReborn/vitaflux.suprx
       (if a ux0:QuickMenuReborn/ folder exists, put it there instead:
        QuickMenuReborn only reads ur0 when there is no ux0 folder)
3. Add these lines to config.txt, merging into existing sections
   (never create a second *KERNEL or *NPXS10015 section):

     *KERNEL
     ur0:tai/vitaflux.skprx

     *NPXS10015
     ur0:tai/vitaflux_settings.suprx

   vitaflux.suprx is loaded by QuickMenuReborn: do not list it in config.txt.
4. Reboot.

Use: hold PS for the switch and slider. Settings > Sound & Display > vitaflux
for 24/7 or schedule, dimming and the rest.

If the Vita doesn't boot: hold L while powering on to skip plugins, then remove
the vitaflux lines from config.txt.
TXT

(cd "$ROOT/dist" && zip -qr "vitaflux-$VER.zip" "vitaflux-$VER")
echo "dist/vitaflux-$VER.zip"
