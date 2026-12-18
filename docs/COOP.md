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
3. Open the external engine console and run:

   ```text
   coop_listen
   ```

The helper queues the reference workflow's `startPrivateListen` command and then runs
`coop_port`. The latter prints the current `net_port` dvar value, which you should share with
the joining player.

You can query the port again at any time with:

```text
coop_port
```

**Important:** `coop_port` reports the configured dvar value only. It does not prove that the
engine successfully bound a UDP socket. If the engine reports `Unknown command "startPrivateListen"`,
the private-listen operation did not run.

## Joining client

1. Start Open-IW5 in Singleplayer.
2. Enter the Private Online Match flow and select the same Special Ops mission before connecting.
3. Open the external engine console and run:

   ```text
   coop_join 192.168.1.50
   ```

Replace `192.168.1.50` with the host PC's LAN IPv4 address. On Windows, find it with
`ipconfig` and use the IPv4 address belonging to the adapter connected to the same LAN.

The helper defaults to port `27016`. If the host's `coop_port` output reports another value,
pass it explicitly:

```text
coop_join 192.168.1.50 27016
```

The equivalent engine command sequence documented by the reference-client guide is:

```text
startPrivateListen
connect 192.168.1.50 27016
```

Both players should run the reference `startPrivateListen` step after entering the Private Online
Match lobby and selecting the mission. The joining helper does this before issuing the native
Singleplayer `connect` command.

## Console limitation

The native Singleplayer in-game `~` console is not implemented by this Open-IW5 branch. Use the
external engine console for these commands. Multiplayer's `~` console implementation is separate
and does not add the missing Singleplayer input path.

## What this does not implement

The commands are workflow wrappers. They do not implement the reference client's separate co-op
private-listen/party component or create a new transport. The current Open-IW5 source does not
contain that component, and the availability and effect of `startPrivateListen` in this runtime
remain unverified. The separate Steam/party requirements have not been established either. A
successful build or a printed `net_port` value does not prove that two clients can join.

A real two-client Windows test must confirm that the host actually listens, the joining client
connects, both players enter the same mission, and the session remains synchronized during gameplay.

Reference workflow:
https://forum.alterware.dev/t/iw5-singleplayer-spec-ops-mp-private-match-guide/1068
