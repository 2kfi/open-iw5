# Client status

Status of the configurable open-iw5 client (`2kfi/open-iw5`, branch `rea-client`). Updated
2026-12-04.

Evidence classes: **CONFIRMED** (observed in a test or in the supplied binaries), **STRONGLY
INFERRED** (derived from binary imports, imports and startup order), **UNKNOWN**. Nothing here has
been observed in a running game.

## Feature status

| Feature | State | Evidence |
| --- | --- | --- |
| INI parser (`src/utils/client_config.cpp`) | done | CONFIRMED — `tests/run_tests.sh`, all checks pass |
| Section/key validation, comments, quoting, duplicates, escaping | done | CONFIRMED — unit tests |
| `[paths]` parsing and validation (basepath, game, aliases) | done | CONFIRMED — unit tests |
| `[client] mode` parsing (`ask`/`multiplayer`/`singleplayer`, `mp`/`sp`) | done | CONFIRMED — unit tests |
| `[client] gametype` parsing and startup forwarding (`+set g_gametype`) | implemented | CONFIRMED that `g_gametype` is the client gametype selector (code xrefs in the supplied `iw5-mod.exe`); in-game effect UNKNOWN |
| `[client] connect` parsing and queuing of the engine's `connect` command | implemented | CONFIRMED that the engine has a console `connect <ip> [port]` command (name pool slot `0xa4038d8`, handler `0xa6fc76b` in the supplied build); in-game effect UNKNOWN |
| `[master] endpoint` parsing and validation | done | CONFIRMED — unit tests |
| `[steam] api` path parsing | done | CONFIRMED — unit tests |
| Master endpoint override (patch the engine's endpoint builder) | implemented | CONFIRMED against the supplied `iw5-mod.exe` — the scanner finds the builder and the patch resolves to the configured address; in-game effect UNKNOWN |
| External `steam_api.dll` (SAPIE) used instead of the built-in API | implemented | UNKNOWN in game — Windows-only path, never compiled here |
| Steam master-server interface speaks the DP master protocol | implemented | CONFIRMED — portable protocol tests; in-game effect UNKNOWN |
| Mode precedence: CLI flags > `[client] mode` > HTML launcher | implemented | UNKNOWN in game — CLI precedence lives in `src/main.cpp`, not covered by the portable tests |
| Config discovery (`-config=`, `-config <path>`, next to the exe) | implemented | UNKNOWN in game — Windows-only code path, never compiled here |
| `[paths]` forwarding via one guarded self-restart (`+set fs_basepath/fs_game`) | implemented | STRONGLY INFERRED — mechanism derived from `GetCommandLineA` imports and engine startup order |
| `[dvars]` / `[commands]` queued with `Cbuf_AddText` after `post_load` | implemented | UNKNOWN — execution order in game not observed |
| `open-iw5-config-tests` Windows test project | added to `premake5.lua` | not built — no MSVC/Wine in this workspace |

## What the client can do today

- Start without the HTML launcher by setting `[client] mode = multiplayer`.
- Start in a specific gametype (`so_survival`, `campaign`, ...) with `[client] gametype`.
- Apply a repeatable set of dvars and console commands at startup.
- Point the client at an install directory and a mod folder through `[paths]`.
- Point the client at a private master server through `[master] endpoint`.
- Use an external Steam API library (SAPIE's) through `[steam] api`.
- Keep working exactly as upstream when no config file exists.

## What is not proven

- That the client compiles. The fork has never been built; the Windows build runbook
  (`docs/BUILD_WINDOWS.md`) was written but never executed.
- That `[paths]` actually mounts the mod. The self-restart is inferred, not observed.
- That dvars and commands are applied in the intended order, or at all, in game.
- That `-config` selection behaves as documented next to the exe.

## Blockers

| Blocker | Detail | Unblocks |
| --- | --- | --- |
| No Windows runtime | open-iw5 is Win32/x86 MSVC only; no Wine either | everything in "not proven" |
| Premake version mismatch | the repo ships `tools/premake5.exe` 5.0.0-beta2; premake 5.0.0-beta8 rejects `FatalCompileWarnings` at `premake5.lua:75` | generating the Visual Studio solution |
| Submodules not initialized | `deps/*` are empty here (large); `git submodule update --init --recursive` is required | linking the client |
| Engine binaries absent | `iw5mp_server.exe` must be in the **current working directory**, SHA-256 `f271c305117b79242e254e9f64bd5aa2993cac8e57975243ebd44cd576418d20` | running the client at all |

## Next steps, in order

1. Build on Windows per `docs/BUILD_WINDOWS.md`; fix compile errors in `src/utils/client_config*`
   and `src/main.cpp` first — they are the only changed files.
2. Run `open-iw5-config-tests.exe` from the repository root (the test loads `config/iw5-client.ini`
   relative to the working directory).
3. Smoke-test `-multiplayer` and `[client] mode`, then a `[paths]` mod folder; use the engine's
   `path` console command to prove the mod path is mounted.
4. Record what was observed in `docs/CONFIG.md` and promote the matching rows above from
   UNKNOWN/STRONGLY INFERRED to CONFIRMED.

## Related

- Test gates: `docs/GATES.md`.
- Singleplayer, Special Ops and campaign: `docs/SP.md`.
- Configuration reference: `docs/CONFIG.md`.
- Windows build and runtime layout: `docs/BUILD_WINDOWS.md`.
- Endpoint evidence and the server-side tooling: [2kfi/iw5-toolkit](https://github.com/2kfi/iw5-toolkit)
  (`iw5c/docs/reverse-engineering/EVIDENCE.md`, `iw5c/docs/reverse-engineering/IW5_MOD.md`).
- Project-wide state: `handoff.md` and `PROJECT_STATUS.md` in `2kfi/iw5-toolkit`.
