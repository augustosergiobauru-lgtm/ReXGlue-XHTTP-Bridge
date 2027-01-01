#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/session-lab
read -r -a cflags <<< "$(pkg-config --cflags libcurl)"
read -r -a libs <<< "$(pkg-config --libs libcurl)"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pthread -Iinclude "${cflags[@]}" \
    src/runtime_http.cpp src/xhttp_bridge.cpp lab/test_authorized_session.cpp \
    "${libs[@]}" -o build/session-lab/test_authorized_session
python3 lab/run_session_lab.py build/session-lab/test_authorized_session
