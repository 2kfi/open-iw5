#!/usr/bin/env bash
# Builds and runs the portable tests: configuration parser, endpoint scanner and master protocol.
# The full client is Windows/MSVC only; these targets have no Windows dependencies.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"

c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
	-I src \
	tests/tests_main.cpp \
	tests/client_config_tests.cpp \
	tests/master_endpoint_tests.cpp \
	tests/master_server_protocol_tests.cpp \
	tests/master_heartbeat_schedule_tests.cpp \
	src/utils/client_config.cpp \
	src/utils/master_endpoint.cpp \
	src/steam/master_server_protocol.cpp \
	-o "$out/client_tests"
"$out/client_tests"
