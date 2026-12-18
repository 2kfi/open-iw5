# Test and release gates

The portable regression suite covers the client INI parser, master endpoint scanner, DP master
protocol serializer/parser, and heartbeat scheduling policy.

## Run locally

    bash tests/run_tests.sh
    TEST_SANITIZERS=1 bash tests/run_tests.sh
    CXX=clang++ TEST_SANITIZERS=1 bash tests/run_tests.sh

## CI

Every pull request and push to master runs GCC and Clang portable suites with ASan/UBSan,
plus Win32 Debug and Release client builds and the complete regression executable in both
configurations. Both Windows configurations are packaged as downloadable workflow artifacts.

## Release

The release workflow runs the portable sanitizer suite and Win32 Release regression suite
before publishing. The Windows release job depends on the portable test job, so a test failure
prevents packaging and publication.

These are unit/regression tests, not in-game integration tests. They do not prove two MW3
clients can establish a LAN co-op session or that a dedicated server registers against a live master.
