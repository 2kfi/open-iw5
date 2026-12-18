# Singleplayer, Special Ops and campaign

What the engine actually contains, and what the client has to be pointed at. Every statement is
labelled **CONFIRMED** (static evidence in the supplied binaries) or **UNKNOWN** (needs a runtime
test). The evidence is recorded in
[2kfi/iw5-toolkit](https://github.com/2kfi/iw5-toolkit) → `iw5c/docs/reverse-engineering/IW5_MOD.md`.

## HTML launcher configuration and Singleplayer startup

The HTML launcher's Settings tab is the intended UI for the client-specific startup configuration.
It stores the launch preference, `fs_basepath`, `fs_game`, gametype, optional connect target,
master endpoint, optional Steam API path, and advanced dvar/command overrides in the selected
`iw5-client.ini`.

The launcher now opens before startup path forwarding. After the user saves settings and chooses
Singleplayer, open-iw5 restarts once with the configured filesystem/gametype values and the
`-singleplayer` flag. The child process skips the forwarding restart and loads the SP engine.

This corrects the startup/configuration flow, but **does not establish the cause of the tester's
original “Not Responding” result**. That still needs a Windows runtime retest with the same game
directory. If it still stalls, capture `console_sp.log` and verify the in-game `path` output.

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

## Console, LAN and co-op status

The SP engine image contains `console_sp.log`, the `con_*` dvars, and the hint string
*"press shift+tilde to open full console"*. That is static evidence about the engine build; it is
not proof that Open-IW5 currently exposes a usable in-game console.

The current `src/module/console.cpp` is an engine-output bridge: it captures console text and
forwards it to the engine's console buffer. It does **not** install a `~` / `VK_OEM_3` input
handler or render a game-overlay console. The reference client binary has separate
`mp_ingame_console` and `coop` components; those are not implemented by the current Open-IW5
source. A key binding alone would not supply the missing overlay.

For Singleplayer, the engine's own hint says **Shift+tilde**. That path still needs a Windows
runtime test on this client. The Multiplayer in-game console overlay is not implemented here.

**CONFIRMED (static)** — the SP engine has a `connect` command. Its handler takes
`connect <ip> [port]`. The client's `[client] connect` option queues the command at startup and
converts `ip:port` into the engine's space-separated form:

```ini
[client]
connect = 192.168.1.10:27015
```

This is a direct IP connection attempt. It does not, by itself, create a Special Ops co-op lobby.

**CO-OP is a separate path from master-server discovery.** The reference client contains a
`CL_CoOpSendConnectRequest` path and a `coop` component. The current Open-IW5 source has no
corresponding `coop` module or `startPrivateListen` command implementation. The
[reference IW5-Mod feature list](https://forum.alterware.dev/t/iw5-mod-feature-list/276) and
[Special Ops connection guide](https://forum.alterware.dev/t/iw5-singleplayer-spec-ops-mp-private-match-guide/1068)
describe a private-listen/direct-connect workflow, but those instructions are not evidence that
the same workflow works in Open-IW5.

The `[master] endpoint` setting redirects **Multiplayer server discovery / registration**. It
does not relay gameplay traffic or implement the separate Singleplayer/Spec Ops peer-connection
path.

LAN-relevant dvars that exist in the client include `net_port`, `net_ip`, `net_queryPort`,
`sv_maxclients`, `sv_allowClientConsole`, `cl_connectionAttempts`, `cl_connectTimeout`,
and the `net_socks*` proxy settings.

**Runtime status:** solo Special Ops has been reported working smoothly. Two-client co-op remains
unverified and is not implemented by the current client-side source.

## What to test

See `docs/GATES.md`, gate 2:

- **G2.1** the campaign runs with `[paths]` pointing at an install,
- **G2.2** Special Ops co-op runs with `[client] gametype = so_survival` and the content in the
  file-system tree,
- **G2.3** LAN in singleplayer (Steam/party path for now).
