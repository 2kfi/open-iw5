# Client status

Status of the configurable open-iw5 client (`2kfi/open-iw5`, default branch `master`). Updated
2026-12-18.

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
| Full game startup and in-game behavior | partially verified | Updated 2026-12-18 tester report: Multiplayer works; Singleplayer launches and solo Special Ops runs smoothly; mission-load delay and two-client co-op remain unverified |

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
| In-game `~` console overlay | not implemented | Current `console` module captures/forwards engine output; it has no game-window key handler or overlay renderer |
| Solo Special Ops | partially verified | Tester reports a solo Special Ops session runs smoothly; content/gametype path only |
| Special Ops LAN helper commands | experimental; runtime pending | `coop_listen` and `coop_join` queue the reference listen/direct-connect sequence; full co-op/party layer is not implemented; no DP master server is required for the direct-IP LAN attempt |
| Minidump generation | implemented | One earlier unhandled SP exception wrote a dump; clean gameplay runs do not create minidumps by design |
| Steam master-server DP protocol encoder/parser | done | CONFIRMED — portable protocol tests; live game interaction UNKNOWN |
| Dedicated-server master heartbeat scheduling | implemented; schedule tests pass in portable suite | Uses the configured interval, completes the challenge response, and retries if no response arrives; live server registration still needs runtime verification |
| Mode selection | implemented | Explicit CLI flags bypass UI; otherwise HTML launcher opens and its saved mode controls the Home launch choices |
| HTML launcher Settings tab | implemented in this PR | Edits and validates launch mode, paths, gametype, connect target, master endpoint, optional Steam API, dvars and commands; writes the selected INI |
| Launcher settings persistence | implemented in this PR | Settings callback parses with the normal INI parser before saving; selected launch mode and bootstrap values are used for startup |
| `[paths]` / gametype startup forwarding | implemented | After the user selects a mode, one guarded restart forwards filesystem/gametype values plus that mode flag |
| `[dvars]` / `[commands]` application | implemented | Windows code compiles; execution timing UNKNOWN |

## Tester runtime report (2026-12-18)

| Area | Result | Notes |
| --- | --- | --- |
| Multiplayer | works | Tester confirms the client launches and Multiplayer works in current testing |
| Singleplayer | launches | Tester confirms the Singleplayer game runs; load time subjectively feels 3–4× slower than the reference client |
| Solo Special Ops | smooth | Tester reports a solo Special Ops session runs smoothly |
| Special Ops co-op | not tested | A two-client session has not been demonstrated |
| In-game `~` console | missing | Tester reports the key does not open an in-game console; source inspection confirms no overlay/key handler |
| Minidumps | expected behavior | No dump was created for later clean sessions; an earlier unhandled exception did write one |
| Private master server | code present; runtime check pending | `[master] endpoint` patches Multiplayer discovery and the Steam master updater; this is separate from co-op |

This report supersedes the older Singleplayer launch result below; the 2026-12-04 report is retained
as historical evidence.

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

Source inspection corrected an earlier hypothesis: selecting Singleplayer from the HTML Home screen
returns the selected mode to the same process; it does not spawn a second process through the
Steam-URL launch hook. The earlier theory that this mode selection itself discarded forwarded
arguments was incorrect.

This PR changes the order deliberately: the HTML launcher opens before startup-only path forwarding,
its Settings tab saves the complete validated configuration, and the selected mode is then added
to the single guarded restart that forwards `fs_basepath`, `fs_game`, and `g_gametype`. This is
designed to make Settings edits effective before the engine initializes its filesystem. The change
still needs a Windows runtime test.

The toolkit's network map separates master discovery (DP/UDP), Demonware backend services,
Steam's in-process API boundary, and gameplay transport (UDP between client and game server/peers).
The master server does not relay match traffic. Its local placement is therefore not, by itself, an
explanation for in-match lag. The current report does not distinguish frame-time stutter from
network latency; the cause remains UNKNOWN pending logs and repeatable measurements.

## Runtime blockers and next verification

The remaining gap is runtime validation, not the basic Windows build:

1. Use the HTML launcher's Settings tab to set the same custom game path and `mode = ask`, save,
   then choose Singleplayer. Verify the engine's `path` output contains the selected install folder.
2. Repeat with Multiplayer and verify the saved master endpoint is used.
3. Determine whether the reported MP drops are frame-time hitches or network latency; capture
   `console_mp.log` plus an in-game FPS/ping observation.
4. If SP still stalls, capture `console_sp.log`; the root cause remains UNKNOWN.
5. Test SAPIE separately when it is in scope; it was not part of this run.
6. Update the feature table only with observed results; do not promote inferred behavior to
   confirmed based on compilation alone.

See [the Windows build runbook](BUILD_WINDOWS.md), [configuration reference](CONFIG.md),
[test gates](GATES.md), and [singleplayer/Special Ops notes](SP.md).
