#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
cxx="${CXX:-c++}"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
flags=(-std=c++17 -Wall -Wextra -Wpedantic -Werror -I src)
if [[ "${TEST_SANITIZERS:-0}" == "1" ]]; then flags+=(-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined); fi
sources=(tests/tests_main.cpp tests/client_config_tests.cpp tests/master_endpoint_tests.cpp tests/master_server_protocol_tests.cpp tests/master_heartbeat_schedule_tests.cpp src/utils/client_config.cpp src/utils/master_endpoint.cpp src/steam/master_server_protocol.cpp)
echo "Compiler: $("$cxx" --version | head -n 1)"
"$cxx" "${flags[@]}" "${sources[@]}" -o "$out/open-iw5-tests"
"$out/open-iw5-tests"
