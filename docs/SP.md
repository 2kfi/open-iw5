# Singleplayer, Special Ops and campaign

What the engine actually contains, and what the client has to be pointed at. Every statement is
labelled **CONFIRMED** (static evidence in the supplied binaries) or **UNKNOWN** (needs a runtime
test). The evidence is recorded in
[2kfi/iw5-toolkit](https://github.com/2kfi/iw5-toolkit) → `iw5c/docs/reverse-engineering/IW5_MOD.md`.

## Startup handoff issue found during runtime investigation

The tester's config uses `mode = ask` with a non-empty `[paths] basepath`. open-iw5 restarts
itself once to forward `+set fs_basepath` before the game filesystem initializes. When the user then
chooses Singleplayer in the HTML launcher, the previous launcher handoff started a new process
with only the executable path and mode flag. It dropped the forwarded filesystem path, so the SP
engine could start without the install directory and stall while looking for game data.

The launcher now preserves the original process command line, including forwarded `+set` values
and an explicit `-config` path, before appending `-singleplayer` or `-multiplayer`. This is a
source-level fix; a Windows runtime retest is still needed. Use the same `mode = ask` config and
select Singleplayer to exercise the previously broken path.

## What is in the engine

**CONFIRMED** — the client engine image contains the Special Ops code and asset roots:

| Content | Where |
| --- | --- |
| Special Ops script namespace | `so_achievement_init`, `so_body_player_*`, `so_c4_array`, `so_campaign`, `so_survival`, … |
| Special Ops asset roots | `maps/_specialops`, `maps/_specialops_code`, `maps/_specialops_battlechatter` |
| Co-op asset roots | `maps/_so_survival`, `maps/_so_survival_code`, `maps/_so_survival_ai`, `maps/_so_survival_perks`, `maps/_so_survival_loot`, `maps/_so_survival_armory`, `maps/_so_survival_challenge`, `maps/_so_survival_dialog` |
| Per-map precache sets | `so_survival_mp_{alpha,paris,bootleg,bravo,carbon,dome,exchange,hardhat,interchange,lambeth,mogadishu,plaza2,radar,seatown,underground,village,italy,park}_precache` |

So the engine side of Special Ops and the campaign is present. What is missing is **data**: the
game content files.

## How content is found

**CONFIRMED** — the *dedicated server* has a DLC zone: `zone\dlc\`, a `<base>%d.sdm` manifest with
size and CRC checks, and a map-pack table (`mp_bootleg`, `mp_bravo`, … `mp_terminal_cls`).

**CONFIRMED** — the *client* has none of that. Its content paths are fastfile formats only:
`%s\%s%s.ff` and `%s\%s\%s.ff`, composed from `fs_basepath` and `fs_game`.

Consequence: **for the client, DLC content has to sit in the normal file-system tree**. There is no
separate DLC root to point at. That is what makes `[paths]` the lever:

```ini
[paths]
basepath = C:\Games\iw5
game = mods/iw5_specialops
```

The folder has to contain the content the engine expects at that path (`zone\`, the fastfiles, the
`.ff` trees). **UNKNOWN** — the exact layout a working Special Ops folder needs; that has to be
observed on a machine that has the content.

## Selecting the gametype

**CONFIRMED** — the client selects the gametype with the **`g_gametype`** string dvar (the engine
reads it when it loads a map; the dedicated server uses `gametype` instead, and there is no
`so_gametype` dvar anywhere).

```ini
[client]
mode = singleplayer
gametype = so_survival
```

The value is forwarded as `+set g_gametype "so_survival"` in the same startup pass as `[paths]`,
because it has to be in place before the first map is loaded.

Names in the engine's gametype pool include `so_survival` (Special Ops co-op), `specialops` and
`campaign`.

**UNKNOWN** — whether the separate `specialops` name (a mode switch rather than a gametype) also has
to be set, and whether it has to be set before the filesystem initializes. It can be set through
`[dvars]` for now:

```ini
[dvars]
specialops = 1
```

## The console in singleplayer

**CONFIRMED** — the SP build has the developer console: it writes `console_sp.log`, it has the
`con_*` dvars, and the engine tells the player to *"press shift+tilde to open full console"*. There
is no `Sys_ShowConsole` symbol in the binary — do not look for one. open-iw5 opens the console by
engine address (`0x470AF0` for SP, `0x5CF590` for MP in the retail images), in both modes.

**CONFIRMED** — the SP build **does** have a console `connect` command. The command names live in
the engine's name pool rather than next to the handlers, which is why a plain string search misses
them: `connect` is pool slot `0xa4038d8`, the handler takes `<ip> [port]`, parses the address with
the engine's own address parser and starts the connection.

So LAN play in singleplayer is a console command:

```
connect 192.168.1.10
connect 192.168.1.10 27015
```

and the client can do it for you at startup:

```ini
[client]
connect = 192.168.1.10:27015
```

LAN-relevant dvars that do exist in the client: `net_port`, `net_ip`, `net_queryPort`,
`sv_maxclients`, `sv_allowClientConsole`, `cl_connectionAttempts`, `cl_connectTimeout`, and the
`net_socks*` proxy settings. There is no `net_maxclients`, `sv_lan` or `dedicated` dvar in the
client.

**UNKNOWN** — whether a Special Ops co-op session can be joined over a LAN address, or only through
the Steam/party path (`CL_CoOpSendConnectRequest`) with `[steam] api` pointing at SAPIE. That needs
two clients.

## What to test

See `docs/GATES.md`, gate 2:

- **G2.1** the campaign runs with `[paths]` pointing at an install,
- **G2.2** Special Ops co-op runs with `[client] gametype = so_survival` and the content in the
  file-system tree,
- **G2.3** LAN in singleplayer (Steam/party path for now).
