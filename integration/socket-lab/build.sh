#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
sdk="$(realpath "$1")"
mkdir -p build/socket-lab
cxx="${CXX:-g++}"
"$cxx" -std=c++20 -O2 -Wall -Wextra -Werror -pthread -I"$sdk/include" \
  integration/socket-lab/probe.cpp "$sdk/src/core/socket_posix.cpp" \
  $(pkg-config --cflags --libs openssl) -o build/socket-lab/probe
python3 integration/socket-lab/run_tls.py build/socket-lab/probe
