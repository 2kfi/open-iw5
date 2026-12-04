#!/usr/bin/env bash
# Builds and runs the portable configuration parser and endpoint scanner tests.
# The full client is Windows/MSVC only; these targets have no Windows dependencies.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"

c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
	-I src tests/client_config_tests.cpp src/utils/client_config.cpp -o "$out/client_config_tests"
"$out/client_config_tests"

c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
	-I src tests/master_endpoint_tests.cpp src/utils/master_endpoint.cpp -o "$out/master_endpoint_tests"
"$out/master_endpoint_tests"
