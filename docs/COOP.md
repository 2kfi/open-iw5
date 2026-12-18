# Special Ops co-op over a local LAN

## No master server setup is required

For a direct-IP LAN attempt, the joining client connects to the host PC's LAN IPv4 address.
You do **not** need to install or run `2kfi/master-server` or `dpmaster`, configure
`[master] endpoint`, or use a public server browser.

The DP master server is for Multiplayer server discovery and registration. It does not relay
gameplay traffic and is not part of this direct Singleplayer peer-connection sequence.

This only rules out the DP master server. It does **not** establish whether the separate Steam/party
API is required by Special Ops co-op; that remains unverified.

## Before connecting

- Put both PCs on the same local network.
- Use compatible Open-IW5 builds and matching MW3 / Special Ops content.
- Make sure the Special Ops content is reachable through the normal `fs_basepath` / `fs_game`
  paths on both PCs.
- Configure `g_gametype = so_survival` for Singleplayer before loading the mission.

## Host

1. Start Open-IW5 in Singleplayer.
2. Enter the Private Online Match flow and select the Special Ops mission.
3. Open the in-game console and run:

   ```text
   coop_listen
   ```

The helper queues the reference workflow's `startPrivateListen` command.

## Joining client

1. Start Open-IW5 in Singleplayer.
2. Enter the Private Online Match flow and select the same mission.
3. Open the in-game console and run:

   ```text
   coop_join 192.168.1.50
   ```

Replace `192.168.1.50` with the host PC's LAN IPv4 address. On Windows, find it with
`ipconfig` and use the IPv4 address belonging to the adapter connected to the same LAN.

The helper's default port is `27016`. You can supply another port explicitly:

```text
coop_join 192.168.1.50 27016
```

The equivalent engine command sequence documented by the reference-client guide is:

```text
startPrivateListen
connect 192.168.1.50 27016
```

The joining client runs `startPrivateListen` before the native Singleplayer `connect` command.

## What this does not prove

The commands are experimental workflow aliases. They do not implement a new transport, the
reference client's full co-op/party component, or a master-server relay.

The availability and effect of `startPrivateListen` in the current Open-IW5 runtime have not yet
been confirmed. The separate Steam/party requirements have not been established either. A green
Debug/Release build does not prove that two clients can join.

A real two-client Windows test must confirm that the host listens, the joining client connects,
both players enter the same mission, and the session remains synchronized during gameplay.

Reference workflow:
https://forum.alterware.dev/t/iw5-singleplayer-spec-ops-mp-private-match-guide/1068
