#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
sdk="$(realpath "$1")"
cxx="${CXX:-g++}"
bash build-host.sh
flags=(-std=gnu++23 -O2 -pthread -Iinclude -isystem "$sdk/include" -isystem "$sdk/thirdparty/fmt/include" -isystem "$sdk/thirdparty/spdlog/include" -isystem "$sdk/thirdparty/simde" -isystem "$sdk/thirdparty/utfcpp/source" -DSPDLOG_COMPILED_LIB -DSPDLOG_FMT_EXTERNAL -DSPDLOG_NO_TZ_OFFSET)
"$cxx" "${flags[@]}" -c integration/direct-hook-check/main.cpp -o build/direct-hook-main.o
"$cxx" "${flags[@]}" -c integration/direct-hook-check/caller.cpp -o build/direct-hook-caller.o
"$cxx" -pthread build/direct-hook-main.o build/direct-hook-caller.o build/librex_xhttp_bridge.a $(pkg-config --libs libcurl) -o build/direct-hook-check
nm --defined-only build/direct-hook-check | grep -E ' T rex_lab_client_status$'
python3 tests/run.py build/direct-hook-check
