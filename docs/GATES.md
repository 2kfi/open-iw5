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

### G1.2 — engine output is captured

1. Start Multiplayer and Singleplayer separately.
2. Confirm the process startup trace is written to `logs/open-iw5-startup.log` and the engine log
   (`console_mp.log` / `console_sp.log`) is produced when the engine reaches that stage.
3. Keep this gate separate from the in-game `~` overlay test.

Expected: engine output is captured. This does **not** prove a keyboard-opened in-game console:
the current Open-IW5 `console` module is an output bridge and does not implement the overlay or
its key handler. See `docs/SP.md`.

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

This gate requires a working Open-IW5 client and Singleplayer startup. The master-server tests
(G1.4/G1.5) and SAPIE test (G1.6) are **not prerequisites** for direct-IP LAN testing.

### G2.1 — the campaign runs

1. Open the HTML launcher's Settings tab and set the MW3 install folder in **Game files**.
2. Leave the launch mode at **Ask every time**, save the settings, then choose Singleplayer on Home.
3. Use the engine's `path` console command and confirm the search path contains the selected
   install folder.

This exercises the full launcher-settings flow: save the config, select a mode, forward filesystem
startup values, and initialize the SP engine.

Expected: the search path contains the install folder and the campaign maps load. If the game still
stalls, capture `console_sp.log`; the root cause is not yet established.

### G2.2 — Special Ops two-client co-op over LAN

**No master server is needed for this direct-IP test.** Do not start `2kfi/master-server` or
`dpmaster`, and do not configure `[master] endpoint` for it. That setting controls Multiplayer
server discovery/registration; it is not a gameplay relay and is separate from this Singleplayer
peer-connection workflow. This does not establish whether the separate Steam/party API is required.

1. Put the same working Special Ops content in both clients' normal `fs_basepath` / `fs_game` trees.
2. Configure `g_gametype = so_survival` for Singleplayer before loading the mission.
3. Put both PCs on the same LAN and start two compatible Open-IW5 clients in Singleplayer.
4. On both clients, enter the Private Online Match flow and select the same Special Ops mission.
5. On the host, open the in-game console and run:

   ```text
   coop_listen
   ```

6. On the joining client, run:

   ```text
   coop_join HOST_LAN_IPV4
   ```

   Replace `HOST_LAN_IPV4` with the host PC's LAN IPv4 address. The helper defaults to port
   `27016`; an alternate port can be supplied as `coop_join HOST_LAN_IPV4 PORT`.

The reference workflow this is based on runs `startPrivateListen` on both clients, then runs
`connect HOST_IP 27016` on the joining client. The helpers queue that sequence and preserve the
engine's native Singleplayer `connect` command.

**Verification limitation:** these are experimental workflow aliases, not a complete co-op
implementation. Open-IW5 does not yet reproduce the reference client's separate co-op/party layer.
The presence and effect of `startPrivateListen` in this runtime, and whether the Steam/party path
is also required, remain unverified. A successful CI build or solo Special Ops session does not
pass this gate.

Expected: G2.2 passes only after two Open-IW5 clients join the same LAN session, both players enter
the same mission, and the session remains synchronized during gameplay.

### G2.3 — Singleplayer direct-IP connection

The SP engine image contains a native `connect HOST_IPV4 [PORT]` command. This can be used to
attempt a direct connection to a listening host without querying a master server:

```text
connect 192.168.1.50 27016
```

This tests direct-IP connectivity only; it does not, by itself, create the Special Ops co-op
listen/party state. The `coop_join` helper queues `startPrivateListen` before this native command.

Expected: direct connection passes only after a Windows runtime test confirms that the second
client reaches the host's session.

## Notes

- The HTML launcher's Settings tab is the UI for open-iw5-specific client configuration. It saves
  launch mode, game paths, networking/master endpoint, optional Steam API, and advanced overrides
  into the same INI file read at startup.
- The client is Win32/x86 and needs MSVC runtime components on the target machine.
- The engine binary is proprietary and is never committed; each tester supplies their own copy.
- Everything in these gates that is marked "expected" is still unverified until someone runs them:
  the evidence classes are in `docs/STATUS.md`.
