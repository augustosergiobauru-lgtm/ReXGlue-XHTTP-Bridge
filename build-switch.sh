#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
DEVKITA64="${DEVKITA64:-$DEVKITPRO/devkitA64}"
CXX="$DEVKITA64/bin/aarch64-none-elf-g++"
AR="$DEVKITA64/bin/aarch64-none-elf-ar"
READELF="$DEVKITA64/bin/aarch64-none-elf-readelf"
PORTLIBS="$DEVKITPRO/portlibs/switch"
for f in "$CXX" "$AR" "$READELF" "$PORTLIBS/include/curl/curl.h" "$PORTLIBS/lib/libcurl.a" "$DEVKITPRO/libnx/lib/libnx.a"; do
 if [[ ! -e "$f" ]]; then printf 'Missing: %s\n' "$f" >&2; exit 2; fi
done
mkdir -p build-switch
flags=(-std=gnu++17 -O2 -g -Wall -Wextra -Werror -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__ -Iinclude -I"$PORTLIBS/include" -I"$DEVKITPRO/libnx/include")
for unit in runtime_http xhttp_bridge; do
 "$CXX" "${flags[@]}" -c "src/$unit.cpp" -o "build-switch/$unit.o"
 "$READELF" -h "build-switch/$unit.o" | grep -E 'Class:|Machine:'
done
"$AR" rcs build-switch/librex_xhttp_bridge.a build-switch/runtime_http.o build-switch/xhttp_bridge.o
printf 'Static Switch-target library built. Final port linkage, SDK callbacks, trust store and runtime TLS must be verified separately.\n'
