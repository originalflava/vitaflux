#!/bin/sh
# Host tests: nl_core logic (schedule, dimming, colour gains), layout injection, and a syntax
# check of vitaflux.c against mock Vita headers. No VitaSDK needed.
set -eu
cd "$(dirname "$0")"
gcc -std=gnu11 -Wall -Wextra -O1 -fsanitize=address,undefined -I../src host_test.c ../src/nl_core.c ../src/nl_layout.c -o host_test
./host_test
gcc -std=gnu11 -Wall -Wextra -O1 -fsanitize=address,undefined -Wno-builtin-declaration-mismatch \
    -Imock -I../src cfgio_host_test.c ../src/nl_cfgio.c ../src/nl_core.c -o cfgio_host_test
./cfgio_host_test
rm -f cfgio_host_test
gcc -std=gnu11 -Wall -Wextra -O1 -fsanitize=address,undefined installer_host_test.c ../installer/tai_cfg.c -o installer_host_test
./installer_host_test
rm -f installer_host_test
for f in vitaflux settings nl_cfgio; do
  gcc -std=gnu11 -Wall -Wextra -Werror -Wno-builtin-declaration-mismatch -fno-builtin -fsyntax-only \
      -Imock -I../sdk -I../src ../src/$f.c
done
echo "syntax check OK"
if [ -n "${VITA_HEADERS:-}" ]; then
  gcc -std=gnu11 -O1 -fsanitize=address,undefined -w -DVF_HOST_TEST -D__VITA_KERNEL__ \
      -include kernel_host_prelude.h -I"$VITA_HEADERS" -I../src -Imock kernel_host_test.c -o kernel_host_test
  ./kernel_host_test
  rm -f kernel_host_test
fi
