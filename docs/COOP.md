# Special Ops co-op connection

Open-IW5 has a Singleplayer-only direct-IP connection bridge. It exposes the engine's existing
address parser and connection routine to the command layer; it does not create a new gameplay
protocol or use the Multiplayer master server as a relay.

## Before connecting

Both players need the same working MW3 content and compatible Open-IW5 builds. The Special Ops
content must be reachable through the normal fs_basepath / fs_game paths. The client does not
implement the dedicated server's separate zone/DLC manifest loader.

The reference IW5-Mod workflow uses a Private Online Match lobby and the native
startPrivateListen command. The host selects a mission before opening the listen path. The joining
client also opens the listen path before connecting to the host's IPv4 address on UDP port 27016.

The startPrivateListen command is native engine behavior observed in the reference-client guide.
Its availability and exact behavior in the current Open-IW5 runtime still need to be verified.

## Host

1. Start Singleplayer and enter the Private Online Match flow.
2. Select the Special Ops mission.
3. Open the in-game console and run:

   coop_listen

This queues the engine's startPrivateListen command.

## Joining client

1. Start Singleplayer and enter the appropriate Special Ops / Private Online Match flow.
2. Select the same mission.
3. Open the in-game console and run:

   coop_join 192.168.1.10

Replace the example address with the host's LAN IPv4 address. The default peer port is 27016.

An alternate port can be supplied:

   coop_join 192.168.1.10 27016

The lower-level command is also available:

   connect 192.168.1.10 27016

The SP-only connect handler resolves the address through the engine's NET_StringToAdr entry point,
sets the port in network byte order, and calls CL_ConnectFromAddress with the active controller index.
Multiplayer command handling is not changed.

## Verification status

This is an implementation bridge, not a confirmed co-op fix. CI can verify that the Win32 client
builds, but only a two-client Windows test can establish that the host starts listening, the joiner
connects, both players enter the same mission, and gameplay remains synchronized.

Reference workflow:
https://forum.alterware.dev/t/iw5-singleplayer-spec-ops-mp-private-match-guide/1068
