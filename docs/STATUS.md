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
| Full game startup and in-game behavior | partially verified | Tester reports Multiplayer launch and online play work; Singleplayer launch hung and is under investigation |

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
| Mode precedence and config discovery | implemented | Multiplayer launch observed; custom-path Singleplayer needs retest |
| `[paths]` startup forwarding and one guarded restart | implemented | Original process restart forwards paths; launcher handoff fix is in this PR and needs runtime retest |
| HTML launcher mode handoff | fixed in this PR | Previously discarded startup arguments when spawning the selected game mode |
| `[dvars]` / `[commands]` application | implemented | Windows code compiles; execution timing UNKNOWN |

## Tester runtime report (2026-12-04)

The following results were reported by a tester using the supplied `iw5-client.ini`:

| Area | Result | Notes |
| --- | --- | --- |
| Client architecture | x86 / Win32 | The open-iw5 client is intentionally 32-bit |
| Master server architecture | x64 / MSVC | The separately built master server ran on the same laptop |
| Master endpoint | `127.0.0.1:20810` | Client pointed to the local master |
| Multiplayer | launch and online play work | Intermittent lag/frame drops reported; cause not established |
| Singleplayer | did not start successfully | Windows marked the process as not responding |
| SAPIE | not tested | No external Steam API was configured |
| Console | not tested | No console-specific verification was supplied |

### Investigation findings

The uploaded config selects `[client] mode = ask` and sets a non-empty `[paths] basepath`.
That combination makes open-iw5 restart itself once to pass `+set fs_basepath` before the engine
initializes its filesystem. The HTML launcher's old mode-selection handler then started a new
process using only the executable path and `-singleplayer` / `-multiplayer`. This discarded the
forwarded filesystem arguments (and any explicit `-config` argument). As a result, selecting
Singleplayer from the launcher could start without the configured MW3 install path. This PR fixes
the launcher handoff by retaining the original command line and appending the selected mode.
Retest is still required to confirm the fix in the Windows runtime.

The toolkit's network map separates master discovery (DP/UDP), Demonware backend services,
Steam's in-process API boundary, and gameplay transport (UDP between client and game server/peers).
The master server does not relay match traffic. Its local placement is therefore not, by itself, an
explanation for in-match lag. The current report does not distinguish frame-time stutter from
network latency; the cause remains UNKNOWN pending logs and repeatable measurements.

## Runtime blockers and next verification

The remaining gap is runtime validation, not the basic Windows build:

1. Retest Singleplayer with the same `mode = ask` + custom `basepath` config and confirm the
   engine's `path` output contains the configured game install directory.
2. Retest Multiplayer and determine whether the reported drops are frame-time hitches or network
   latency; capture `console_mp.log` plus an in-game FPS/ping observation.
3. Verify `-multiplayer` and `[client] mode` startup selection and `[paths]` output.
4. Verify dvar/command timing, gametype startup, server connection, and master endpoint override.
5. Test SAPIE separately when it is in scope; it was not part of this run.
6. Update the feature table only with observed results; do not promote inferred behavior to
   confirmed based on compilation alone.

See [the Windows build runbook](BUILD_WINDOWS.md), [configuration reference](CONFIG.md),
[test gates](GATES.md), and [singleplayer/Special Ops notes](SP.md).
