# Special Ops co-op workflow helpers

Open-IW5 adds two Singleplayer-only convenience commands for the documented Special Ops peer workflow.
They do not implement a new networking protocol, create a listen socket, or use the Multiplayer
master server as a relay.

## Before connecting

Both players need the same working MW3 content and compatible Open-IW5 builds. Special Ops content
must be reachable through the normal fs_basepath / fs_game paths.

The reference IW5-Mod guide describes a Private Online Match lobby, mission selection, then
startPrivateListen on both clients. The joining client follows it with the engine's native
connect HOST_IP 27016 command. The current client already has a native Singleplayer connect
command; Open-IW5 deliberately does not override it.

## Host

1. Start Singleplayer and enter the Private Online Match flow.
2. Select the Special Ops mission.
3. Open the in-game console and run coop_listen.

This queues startPrivateListen through the engine command buffer.

## Joining client

1. Start Singleplayer and enter the appropriate Private Online Match flow.
2. Select the same mission.
3. Open the in-game console and run coop_join 192.168.1.10.

Replace the example with the host's LAN IPv4 address. The default port is 27016.
An alternate port can be supplied with coop_join 192.168.1.10 27016.

coop_join queues the documented sequence: startPrivateListen, then the engine-native
connect HOST_IPV4 PORT command.

## Verification status

The aliases compile, but this is not yet a confirmed co-op fix. The reference binary contains a
coop component and a CL_CoOpSendConnectRequest wrapper; the current Open-IW5 source does not yet
reproduce that client-side co-op layer. The availability and effect of startPrivateListen in the
current runtime also need verification.

Only a two-client Windows test can establish that the host actually listens, the joiner connects,
both players enter the same mission, and the session remains synchronized.

Reference workflow:
https://forum.alterware.dev/t/iw5-singleplayer-spec-ops-mp-private-match-guide/1068
