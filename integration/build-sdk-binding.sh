#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk="$(realpath "$1")"
DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
DEVKITA64="${DEVKITA64:-$DEVKITPRO/devkitA64}"
bin="$DEVKITA64/bin"
python3 integration/prepare-sdk.py --sdk-copy "$sdk"
# Actual public SDK headers, not a mock. Keep the SDK source in the disposable
# checkout; only the bridge object and explicitly authored integration code ship.
mkdir -p build-integration
flags=(-std=gnu++23 -O2 -g -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__ -DREX_XHTTP_EXPERIMENTAL_BINDING=1 -DSPDLOG_COMPILED_LIB -DSPDLOG_FMT_EXTERNAL -DSPDLOG_NO_TZ_OFFSET -Iinclude -Iintegration -isystem "$sdk/switch_compat" -I"$sdk/include" -I"$sdk/thirdparty/fmt/include" -I"$sdk/thirdparty/spdlog/include" -I"$sdk/thirdparty/simde" -I"$sdk/thirdparty/utfcpp/source" -I"$DEVKITPRO/libnx/include" -I"$DEVKITPRO/portlibs/switch/include")
"$bin/aarch64-none-elf-g++" "${flags[@]}" -c integration/rex_sdk_binding.cpp -o build-integration/rex_sdk_binding.o
"$bin/aarch64-none-elf-readelf" -h build-integration/rex_sdk_binding.o | grep -E 'Class:|Machine:'
"$bin/aarch64-none-elf-nm" --defined-only build-integration/rex_sdk_binding.o | grep -E ' T __imp__NetDll_XHttp'
count="$("$bin/aarch64-none-elf-nm" --defined-only build-integration/rex_sdk_binding.o | grep -c ' T __imp__NetDll_XHttp')"
test "$count" = 12
# Link the independently built HTTPS bridge archive with the genuine SDK binding
# in a single relocatable object. Remaining SDK/libcurl symbols resolve in the
# full port link; do not mislabel this as an NRO or an executable.
bash build-switch.sh
"$bin/aarch64-none-elf-ld" -r -o build-integration/rex_xhttp_sdk_combined.o build-integration/rex_sdk_binding.o --whole-archive build-switch/librex_xhttp_bridge.a --no-whole-archive
"$bin/aarch64-none-elf-readelf" -h build-integration/rex_xhttp_sdk_combined.o | grep -E 'Class:|Machine:'
"$bin/aarch64-none-elf-nm" --defined-only build-integration/rex_xhttp_sdk_combined.o | grep -E ' T __imp__NetDll_XHttp'
# Verify the real SDK networking translation unit with the 12 guarded stubs.
# Its object is used for link validation only and not uploaded/distributed.
"$bin/aarch64-none-elf-g++" "${flags[@]}" -c "$sdk/src/kernel/xam/xam_net.cpp" -o build-integration/xam_net_guarded.o
"$bin/aarch64-none-elf-ld" -r -o build-integration/validation_only.o build-integration/xam_net_guarded.o build-integration/rex_xhttp_sdk_combined.o
"$bin/aarch64-none-elf-nm" --defined-only build-integration/validation_only.o > build-integration/validation-symbols.txt
grep -E ' T __imp__NetDll_XHttp' build-integration/validation-symbols.txt
test "$(grep -c ' T __imp__NetDll_XHttp' build-integration/validation-symbols.txt)" = 24
for stub in SetStatusCallback QueryAuthSchemes SetCredentials; do
  "$bin/aarch64-none-elf-nm" --defined-only build-integration/xam_net_guarded.o | grep " T __imp__NetDll_XHttp$stub$"
done
echo "SDK xam_net.cpp + binding partial link verified: 24 exports, 12 bridge implementations and 12 original stubs. Final SDK link and physical Switch test remain."
