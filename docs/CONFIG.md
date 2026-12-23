# Client configuration

`open-iw5` has a small startup configuration layer for launch mode, game paths, master-server
discovery, optional Steam API replacement, and advanced dvar/command overrides. It is a plain
INI-style file read at startup, stored locally by the user, and never required.

**The HTML launcher's Settings tab is the main configuration UI.** It edits launch mode, game
paths, gametype, optional server connection, master-server endpoint, optional external Steam API
(such as SAPIE), and advanced dvar/command overrides. It saves these values to the same local INI
file the startup code already reads, so the UI and runtime share one source of truth.

The INI remains directly editable and can still be selected with `-config`. The launcher's
Browse buttons help select the MW3 install folder and an external `steam_api.dll`; leaving the
Steam API path empty uses the built-in implementation.

Feature-by-feature status, including what is verified and what is not, is in `docs/STATUS.md`.

## Location and selection

1. `-config=<path>` on the command line.
2. `-config <path>` (separate argument).
3. `iw5-client.ini` in the folder containing `open-iw5.exe`.

A missing default file is fine. A missing explicit `-config` path logs a warning. Relative explicit
`-config` paths are resolved against the directory containing `open-iw5.exe`; absolute paths are
used as supplied.

At process startup, open-iw5 sets its working directory to the directory containing
`open-iw5.exe`. This makes runtime files such as `iw5mp_server.exe` resolve consistently when the
client is launched from Steam, a shortcut, a terminal, or another working directory. A child
process created for startup path forwarding uses the same executable directory. Relative paths
inside the INI (such as `[paths] basepath` and `[steam] api`) continue to resolve against the INI
file's directory.

## Format

```ini
# comments start with # or ;
[client]
mode = ask                 ; ask | multiplayer | singleplayer (mp/sp accepted)

[paths]
basepath = C:\Program Files (x86)\Call of Duty MW3
game = mods/mp_example     ; empty or omitted = base game

[dvars]
net_port = 27015
; fs_basepath / fs_game belong in [paths]

[commands]
seta sv_maxclients 18
map_rotate
```

Rules:

- Section names are case-insensitive. Unknown sections and unknown keys are reported and ignored.
- Dvar names must match `[A-Za-z0-9_]+`. Duplicates are reported; the last value wins.
- Values are trimmed. A matching pair of surrounding quotes is removed. An inline `;` or `#`
  comment is only recognised outside quotes and after whitespace, so `a;b` survives.
- Every non-empty line in `[commands]` is a command, executed in file order. No `=` is required.
- Parsing never throws and never aborts the client: problems become line-numbered warnings.

## Startup paths (`fs_basepath`, `fs_game`)

The `[paths]` section selects the install directory and the game/mod folder:

```ini
[paths]
basepath = C:\Program Files (x86)\Call of Duty MW3   ; fs_basepath
game = mods/mp_example                               ; fs_game, relative to basepath
```

- `basepath` is resolved against the directory containing the config file when it is relative, and
  normalised to the platform separator. It is passed to the engine unchanged otherwise.
- `game` must be a relative folder (no drive letter, no leading slash, no `.`/`..` components) and
  is normalised to `/`. An empty value (or omitting the key) leaves the base game active.
- `fs_basepath` / `fs_game` are accepted as aliases for `basepath` / `game`.
- Putting `fs_basepath`, `fs_game` or `fs_homepath` in `[dvars]` only queues a `seta` after the
  engine has already initialised its filesystem, so those entries are flagged and should be moved
  to `[paths]`.

### How and why the client restarts once

The engine reads both values while it initialises its filesystem, which happens after open-iw5 has
loaded the engine image but before the command buffer used by `[dvars]` is drained. Queuing
`seta fs_game` at that point is too late for mod mounting.

When the configured game root differs from the directory containing `open-iw5.exe`, or
when `fs_game` / `g_gametype` needs forwarding, the client therefore starts itself one more time
with the original command line plus. Game-root comparison normalizes path separators and uses
Windows case-insensitive path semantics, so spelling the executable's own directory with a different
separator or letter casing does not cause an unnecessary restart.


```
+set fs_basepath "<basepath>" +set fs_game "<game>"
```

The child is marked with the `IW5_CLIENT_PATHS_FORWARDED` environment variable so it does not loop;
the parent exits immediately after a successful spawn. If `CreateProcess` fails the client reports
an error instead of starting with the wrong filesystem.

The HTML launcher is shown **before** this restart. The user can edit and save the Settings tab,
then choose Singleplayer or Multiplayer. open-iw5 then starts itself once with the original command
line, the saved `+set fs_basepath` / `+set fs_game` / `+set g_gametype` values, and the selected
mode flag. The child is marked with `IW5_CLIENT_PATHS_FORWARDED`, so it does not restart again.

Evidence for the mechanism: both supplied engine binaries import `GetCommandLineA`, and open-iw5
maps the engine into its own process, so the engine parses the host process command line during
startup. `+set` is the engine's own startup dvar syntax. This is **strongly inferred from the
binaries' imports and the engine's startup order, not verified in a running game here** — no
Windows runtime exists in this workspace. If a future test shows the engine ignores the forwarded
arguments, the fallback would have to move into the engine's filesystem init, which open-iw5
already hooks.

## When values are applied

After `game::initialize` and `module_loader::post_load`, the client queues:

1. each `[dvars]` entry as `seta <name> "<escaped value>"`,
2. each `[commands]` line verbatim,

into the engine command buffer with `Cbuf_AddText`. The engine executes the queue when its command
processing runs, which is the same mechanism open-iw5 already uses for bindings and console
commands. Dvars that do not exist yet are therefore created or set by the engine's own `seta`
handler rather than by touching `dvar_t` pointers early.

This ordering has **not** been verified in a running game either. Treat dvar/command application as
unverified until it is exercised on Windows.

## Connecting to a server

```ini
[client]
connect = 192.168.1.10:27015
```

The engine has a console `connect` command that takes an address and an optional port. This key
queues that command after startup; `ip`, `ip:port` and `ip port` are accepted. The config parser
converts `ip:port` into the engine's space-separated `connect ip port` syntax.

The current client does not yet implement the in-game `~` console overlay, so this setting is the
available way to queue a one-shot direct connection without typing into an in-game console. It
does not create a Special Ops co-op lobby or replace the co-op private-listen / peer-connection
path.

## Gametype

```ini
[client]
gametype = so_survival
```

The client selects the gametype with the `g_gametype` string dvar — the engine reads it when it
loads a map, and the server side uses `gametype` instead. The value is forwarded as
`+set g_gametype "..."` in the same startup pass as `[paths]`, because it has to be in place before
the first map is loaded.

Names that exist in the engine's gametype pool include `so_survival` (Special Ops co-op),
`specialops` and `campaign`. The name is only checked for shape here; the engine reports an
unknown gametype itself.

## Master-server endpoint

```ini
[master]
endpoint = 127.0.0.1:20810
```

The engine does not read the master address from a dvar. It builds `204.216.214.159:20810` from
two 16-byte blobs that are XORed at runtime and from the port literal `0x514a`, formats the result
with `"%s:%hu"` and hands it to the engine address parser. `net_masterServerPort` is a registered
dvar name but no code references it, so it cannot redirect the lookup.

`[master] endpoint` therefore patches that builder in memory: the XOR blobs are rewritten so the
engine resolves the configured address, and the port literal is replaced. The patch is applied
after the engine is loaded and before it initializes, so it is in place before the first server
list query.

- The host is resolved once at startup; a hostname is resolved to its IPv4 address because the
  engine can only build an IP literal.
- The builder is located by pattern, not by a fixed address, so the patch works with any engine
  build that uses the same construction. The scanner is `src/utils/master_endpoint.cpp` and is unit
  tested; `master_endpoint_scan.py` in `2kfi/iw5-toolkit` runs the same algorithm offline against
  a binary.
- Without this key the client keeps the baked endpoint and behaves exactly as upstream.

The dedicated server is a different story: `iw5mp_server.exe` has no baked endpoint at all; it
takes the master address from the Steam master-server interface. The client redirects engine
discovery and adds the same endpoint to its built-in updater so the dedicated server can register
with the private master. The updater sends a heartbeat, answers the master's
`getinfo <challenge>` with `infoResponse`, then repeats the heartbeat after the configured interval
(default 30 seconds). Failed endpoint resolution is logged during startup.
This setting is for Multiplayer server discovery and registration. It does not relay match
traffic and it does not enable Singleplayer / Spec Ops co-op; those use a separate peer or
party connection path.

The dedicated server is a different story: `iw5mp_server.exe` has no baked endpoint at all, it
takes the master address from the Steam master-server interface. That interface used to be a stub,
so a server run by this client never registered anywhere and the engine reported `No Steam Master
Servers found. Server will be LAN visible only.`. It now speaks the DP master protocol
(`heartbeat`, `getinfo <challenge>`, `infoResponse`), and `[master] endpoint` is registered with it,
so a server started by this client shows up in our master server.

## Steam API

```ini
[steam]
api = C:\Games\iw5\sapie\steam_api.dll
```

By default the client uses its own built-in Steam API implementation. When `[steam] api` points at
a `steam_api.dll`, that library is loaded and the engine's `steam_api.dll` imports are resolved to
it instead. This is how SAPIE's library is used: friends, lobbies and server lists then go through
SAPIE rather than the built-in stubs.

SAPIE additionally needs `sapie_server.txt` (host:port) and `steam_appid.txt` next to the game
executable; those files are read by SAPIE's own library, not by this client.

When an external Steam API is configured, open-iw5 sets the process-scoped `SAPIE_APP_ID` after
the user has selected a mode and before SAPIE is loaded. Singleplayer uses App ID `42680`;
multiplayer uses `42690`. This explicit process value takes precedence over a shared
`steam_appid.txt`, so the two modes do not race or inherit the wrong ID from a common install.

## Mode precedence

1. Explicit `-multiplayer` / `-singleplayer` command-line flags bypass the launcher.
2. Otherwise the HTML launcher opens. Its saved `[client] mode` controls whether Home shows both
   choices (`ask`) or one configured launch button (`singleplayer` / `multiplayer`).
3. Choosing a mode saves the current form and starts the selected mode.

The default `ask` mode shows both launch choices. The Settings tab remains accessible before every
normal launcher-based launch.

## What is deliberately not configurable

**The master-server endpoint of the stock client.** This is the engine's own limitation, not the
configuration layer's: `iw5-mod.exe` builds `204.216.214.159:20810` from obfuscated immediates
(`0xa71b66d` in that build) and passes the resulting string straight to the engine address parser.
The registered `net_masterServerPort` dvar is not consumed by that builder, and the endpoint is an
IP literal, so a hosts-file redirect cannot move it either. In this fork the endpoint *can* be
changed with `[master] endpoint`, which patches the builder in memory; the stock client has no such
option.

## Validation

```bash
./tests/run_tests.sh     # portable parser tests, no Windows headers
```

The same tests are available to Windows builds as the `open-iw5-config-tests` project added to
`premake5.lua`. See `docs/BUILD_WINDOWS.md` for the MSVC build, the premake version mismatch and
the runtime layout needed to test `[paths]` in game.

Note: generating the Visual Studio solution in this workspace with premake 5.0.0-beta8 fails on an
existing upstream setting (`flags { "FatalCompileWarnings" }` is rejected by that version). That is
independent of the configuration code; upstream builds with its own pinned premake.


## SAPIE external Steam API mode handoff

When `[steam] api` points to SAPIE's external `steam_api.dll`, open-iw5 sets `SAPIE_APP_ID` after the user selects a mode and before loading the engine binary. The value is `42680` for single-player and `42690` for multiplayer. SAPIE treats this process-scoped value as higher priority than `steam_appid.txt`, so a stale static file cannot force the wrong mode ID. The variable is not set when the built-in Steam API is used, preserving standalone behavior.
