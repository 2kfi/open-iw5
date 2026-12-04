#!/usr/bin/env bash
# Builds and runs the portable configuration parser tests.
# The full client is Windows/MSVC only; this target has no Windows dependencies.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)/client_config_tests"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
	-I src tests/client_config_tests.cpp src/utils/client_config.cpp -o "$out"
"$out"
