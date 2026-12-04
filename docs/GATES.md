# Test gates

A gate is a list of checks that can be run against a build of this client. Each gate says what to
do, what to expect and what the result proves. Gates are ordered: a later gate assumes the earlier
ones passed.

## GATE 1 — the client starts and talks to our services

Build: GitHub Actions on `2kfi/open-iw5` (`.github/workflows/build.yml`), artifact
`open-iw5-client-win32` (contains `open-iw5.exe`, `iw5-client.ini` and the docs).
The build also runs `open-iw5-config-tests.exe`, so the parser is checked before the binary is
handed over.

Latest green build: `https://github.com/2kfi/open-iw5/actions/runs/47297341150` — the artifact
holds a 32-bit `open-iw5.exe` (image base `0x400000`, sections `.payload`, `.fptable`, `.cld`,
`.clr`, `.main`, `.rsrc`) with SHA-256
`18a5db593d7c8522214e3ae45907291977bcf2562b59d2026560c8e059d047f3`.

### G1.1 — the client starts

1. Copy `open-iw5.exe` into a folder.
2. Put `iw5mp_server.exe` (SHA-256
   `f271c305117b79242e254e9f64bd5aa2993cac8e57975243ebd44cd576418d20`) in the **current working
   directory** — the loader reads it from there, not from the exe folder.
3. Start `open-iw5.exe` from that folder.

Expected: the launcher appears, or the client starts directly when `[client] mode` is set.

### G1.2 — the console is there and LAN works

1. The client shows its console window (`Sys_ShowConsole` is called by the client).
2. Type `connect 127.0.0.1` (or the LAN address of a dedicated server) in the console.

Expected: the client connects. This proves the console and the LAN path.

### G1.3 — the configuration file is read

1. Put `iw5-client.ini` next to `open-iw5.exe`:

   ```ini
   [client]
   mode = multiplayer

   [master]
   endpoint = 127.0.0.1:20810

   [commands]
   echo config loaded
   ```

2. Start the client.

Expected: the HTML launcher still opens (a saved `[client] mode` does not bypass it; only an
explicit `-multiplayer` / `-singleplayer` command-line flag does). The client loads the config, the
launcher's Home screen reflects the saved mode, and after selecting Multiplayer the console shows the
configured master endpoint (`Master endpoint overridden: 204.216.214.159:20810 -> 127.0.0.1:20810`).

### G1.4 — the client talks to our master

1. Start a master server: `2kfi/master-server` (branch `rea-fork`) or `dpmaster/` from
   `2kfi/iw5-toolkit`, both on UDP `20810`.
2. Start a dedicated server that registers with it (the client can host one, see G1.5).
3. In the client, open the server browser.

Expected: the private server is listed. This proves the endpoint override works in game — the one
thing that could not be proven without a Windows runtime.

### G1.5 — a dedicated server registers with our master

1. Start the client with `+set dedicated 1` (or use a dedicated server build) and the same
   `[master] endpoint`.
2. Watch the master server log.

Expected: the master logs `Server registered for game IW5`. Before this change the engine reported
`No Steam Master Servers found. Server will be LAN visible only.`

### G1.6 — SAPIE provides the Steam API

1. Get SAPIE's 32-bit `steam_api.dll` and put `sapie_server.txt` (host:port) and `steam_appid.txt`
   next to the game executable.
2. Add to `iw5-client.ini`:

   ```ini
   [steam]
   api = C:\Games\iw5\sapie\steam_api.dll
   ```

3. Start the client and sign in to SAPIE.

Expected: the client shows up in SAPIE's session list, and friends and lobbies work through SAPIE
instead of the built-in stubs.

## GATE 2 — single player with Special Ops and campaign

Depends on GATE 1 passing.

### G2.1 — the campaign runs

1. Open the HTML launcher's Settings tab and set the MW3 install folder in **Game files**.
2. Leave the launch mode at **Ask every time**, save the settings, then choose Singleplayer on Home.
3. Use the engine's `path` console command and confirm the search path contains the selected
   install folder.

This exercises the full launcher-settings flow: save the config, select a mode, forward filesystem
startup values, and initialize the SP engine.

Expected: the search path contains the install folder and the campaign maps load. If the game still
stalls, capture `console_sp.log`; the root cause is not yet established.

### G2.2 — Special Ops co-op runs

1. Put the Special Ops content where the client can reach it. The client has **no** DLC zone
   machinery (the dedicated server has `zone\dlc\` + `.sdm` manifests, the client does not), so the
   content has to sit in the normal file-system tree under `fs_basepath`/`fs_game`.
2. In the HTML launcher's Settings tab, set **Gametype** to `so_survival` and choose Singleplayer.
   The value is saved and forwarded as `+set g_gametype "so_survival"` before the engine loads a map.
3. Start a session and check the console for the gametype.

Expected: the Special Ops gametype is selectable and a co-op session can be hosted. The engine
contains the `so_survival` asset roots (`maps/_so_survival*`) and the per-map precache sets, so the
missing pieces are data files, not engine code.

### G2.3 — LAN in singleplayer

The SP build has the developer console (shift+tilde) and **does** have a console `connect` command
(the command names live in the engine's name pool, which is why a plain string search misses them).
open-iw5 opens the console in both modes.

1. Type `connect 192.168.1.10` (or `connect 192.168.1.10 27015`) in the console, or set
   `[client] connect = 192.168.1.10:27015` and let the client queue it.
2. Start a dedicated server on that machine.

Expected: the client connects. LAN-relevant dvars that exist: `net_port`, `net_ip`,
`sv_maxclients`, `sv_allowClientConsole`.

Unknown: whether a Special Ops co-op session can be joined this way, or only through the
Steam/party path (`CL_CoOpSendConnectRequest`) with `[steam] api` pointing at SAPIE.

Expected result of GATE 2: a standalone singleplayer client with the campaign and Special Ops
co-op, without the launcher.

## Notes

- The HTML launcher's Settings tab is the UI for open-iw5-specific client configuration. It saves
  launch mode, game paths, networking/master endpoint, optional Steam API, and advanced overrides
  into the same INI file read at startup.
- The client is Win32/x86 and needs MSVC runtime components on the target machine.
- The engine binary is proprietary and is never committed; each tester supplies their own copy.
- Everything in these gates that is marked "expected" is still unverified until someone runs them:
  the evidence classes are in `docs/STATUS.md`.
