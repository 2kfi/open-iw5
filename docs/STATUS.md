# Client status

Status of the configurable open-iw5 client (`2kfi/open-iw5`, default branch `master`). Updated
2026-12-04.

Evidence classes: **CONFIRMED** (observed in CI, a test, or the supplied binaries),
**STRONGLY INFERRED** (derived from binary imports and startup order), **UNKNOWN** (not exercised in
a running game). A successful compile is not evidence of correct in-game behavior.

## Build and test status

| Check | State | Evidence |
| --- | --- | --- |
| Windows Release/Win32 client compilation | passed | CONFIRMED — current master Actions build completed successfully |
| Windows config-test target compilation | passed | CONFIRMED — built in the same Windows workflow |
| Windows config-test execution | passed | CONFIRMED — workflow runs `open-iw5-config-tests.exe` and completed successfully |
| Portable configuration/endpoint/protocol tests | passed | CONFIRMED — `tests/run_tests.sh` |
| Full game startup and in-game behavior | not verified | Requires the matching MW3 runtime files and an interactive Windows session |

The current GitHub Actions workflow is the reproducible source for the Windows build and test
result. Its downloadable artifact is named `open-iw5-client-win32`.

## Feature status

| Feature | State | Evidence |
| --- | --- | --- |
| INI parser, sections, keys, comments, quoting, duplicates and escaping | done | CONFIRMED — portable test suite |
| `[paths]` parsing and validation (`basepath`, `game`, aliases) | done | CONFIRMED — portable test suite |
| `[client] mode` parsing | done | CONFIRMED — portable test suite |
| `[client] gametype` parsing | implemented | CONFIRMED — parser tests and engine code references; in-game effect UNKNOWN |
| `[client] connect` parsing | implemented | CONFIRMED — parser tests and engine command reference; in-game connection UNKNOWN |
| `[master] endpoint` parsing and patch scanner | done | CONFIRMED — portable scanner tests against the supplied binary; in-game server listing UNKNOWN |
| `[steam] api` path parsing | done | CONFIRMED — portable test suite; external DLL loading UNKNOWN at runtime |
| Steam master-server DP protocol encoder/parser | done | CONFIRMED — portable protocol tests; live game interaction UNKNOWN |
| Mode precedence and config discovery | implemented | Windows code compiles; runtime behavior UNKNOWN |
| `[paths]` startup forwarding and one guarded restart | implemented | STRONGLY INFERRED — based on engine command-line import and startup order |
| `[dvars]` / `[commands]` application | implemented | Windows code compiles; execution timing UNKNOWN |

## Runtime blockers and next verification

The remaining gap is runtime validation, not the basic Windows build:

1. Run with the matching `iw5mp_server.exe` and game data in the expected working directory.
2. Verify `-multiplayer` and `[client] mode` startup selection.
3. Verify `[paths]` by checking the engine's `path` output for the selected mod directory.
4. Verify dvar/command timing, gametype startup, server connection, master endpoint override, and
   external SAPIE DLL loading.
5. Update the feature table only with observed results; do not promote inferred behavior to
   confirmed based on compilation alone.

See [the Windows build runbook](BUILD_WINDOWS.md), [configuration reference](CONFIG.md),
[test gates](GATES.md), and [singleplayer/Special Ops notes](SP.md).
