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

### G2.2 — Special Ops two-client co-op

1. Put the Special Ops content in the normal `fs_basepath` / `fs_game` tree.
2. Configure `g_gametype = so_survival` for Singleplayer before the mission loads.
3. Start two Open-IW5 clients in Singleplayer and enter the Private Online Match flow.
4. Host: select a Special Ops mission and run `coop_listen` in the in-game console.
5. Joiner: select the same mission and run `coop_join HOST_IPV4` (default UDP port `27016`).
6. Confirm both clients enter the same mission and can see each other in-game.

The helper queues the reference workflow's startPrivateListen command on both clients, then
the joiner runs the engine's native SP connect command. The reference binary also has a separate
coop component and CL_CoOpSendConnectRequest path that is not yet reproduced in Open-IW5.
startPrivateListen availability must be confirmed in the current runtime.

Expected: G2.2 passes only after two Open-IW5 clients join the same session and both players
remain synchronized through gameplay. A solo Special Ops session is not sufficient evidence.

### G2.3 — Singleplayer direct-IP connection

1. Start a host session that is listening through the Special Ops Private Online Match flow.
2. On a second client, run `connect HOST_IPV4 27016` or `coop_join HOST_IPV4`.
3. Confirm the joiner reaches the host's session.

The engine-native SP connect HOST_IPV4 PORT command already exists in the engine. The
coop_join helper queues that command after startPrivateListen; its default port is 27016.
This is separate from [master] endpoint, which only controls Multiplayer server discovery and
registration.

Expected: direct connection passes only when two Open-IW5 clients establish the same session.
The helper compiles, but the Special Ops listen/party behavior remains unverified until this test.

## Notes

- The HTML launcher's Settings tab is the UI for open-iw5-specific client configuration. It saves
  launch mode, game paths, networking/master endpoint, optional Steam API, and advanced overrides
  into the same INI file read at startup.
- The client is Win32/x86 and needs MSVC runtime components on the target machine.
- The engine binary is proprietary and is never committed; each tester supplies their own copy.
- Everything in these gates that is marked "expected" is still unverified until someone runs them:
  the evidence classes are in `docs/STATUS.md`.
