#!/bin/sh
# Usage: scripts/build.sh
# Builds vitaflux.skprx, vitaflux.suprx and vitaflux_settings.suprx into ./out/
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
[ -n "${VITASDK:-}" ] || { echo "VITASDK is not set: export VITASDK=/usr/local/vitasdk" >&2; exit 1; }

cmake -S "$ROOT/src" -B "$ROOT/build"
cmake --build "$ROOT/build"

# Kernel code must never use the FPU: a single VFP/NEON instruction run at
# boot crashes the Vita right after the PS logo.
KELF="$ROOT/build/vitaflux_kernel"
[ -f "$KELF" ] || { echo "missing $KELF" >&2; exit 1; }
NVFP=$(arm-vita-eabi-objdump -d "$KELF" | grep -cE '\sv(ldr|str|mov|add|sub|mul|div|cvt|cmp|mrs|msr|push|pop|ld1|st1|dup|neg|abs)' || true)
if [ "$NVFP" != "0" ]; then
  echo "REFUSING: vitaflux kernel module contains $NVFP FPU/NEON instructions." >&2
  exit 1
fi
echo "kernel FPU check: 0 VFP/NEON instructions"

mkdir -p "$ROOT/out"
cp "$ROOT/build/vitaflux.skprx" "$ROOT/build/vitaflux.suprx" "$ROOT/build/vitaflux_settings.suprx" "$ROOT/out/"
# Installer app (embeds the three plugins above)
cmake -S "$ROOT/installer" -B "$ROOT/build/installer" -DPAYLOAD="$ROOT/out"
cmake --build "$ROOT/build/installer"
cp "$ROOT/build/installer/vitaflux_installer.vpk" "$ROOT/out/"

echo
echo "Built:"
ls -l "$ROOT/out"
