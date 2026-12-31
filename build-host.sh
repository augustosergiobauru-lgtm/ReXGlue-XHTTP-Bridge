#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
cxx="${CXX:-g++}"
ar="${AR:-ar}"
read -r -a curl_cflags <<< "$(pkg-config --cflags libcurl)"
read -r -a curl_libs <<< "$(pkg-config --libs libcurl)"
flags=(-std=c++17 -Wall -Wextra -Werror -pthread -Iinclude)
for unit in runtime_http xhttp_bridge; do
 "$cxx" "${flags[@]}" "${curl_cflags[@]}" -c "src/$unit.cpp" -o "build/$unit.o"
done
"$ar" rcs build/librex_xhttp_bridge.a build/runtime_http.o build/xhttp_bridge.o
for test in test_runtime test_bridge; do
 "$cxx" "${flags[@]}" "tests/$test.cpp" build/librex_xhttp_bridge.a "${curl_libs[@]}" -o "build/$test"
 python3 tests/run.py "build/$test"
done
"$cxx" "${flags[@]}" -Iintegration integration/test_close_dispatch.cpp build/librex_xhttp_bridge.a "${curl_libs[@]}" -o build/test_close_dispatch
build/test_close_dispatch
