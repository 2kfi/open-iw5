# Native Multiplayer in-game console

Open-IW5 uses the Call of Duty engine's existing native Multiplayer console. There is no
separate Win32 overlay, GDI renderer, or replacement text field.

## Controls

- Press the grave / tilde key (~) to open the native drop-down console.
- Press Shift+tilde to open the native full console, including its output view.
- Type commands into the game's own console field and press Enter.
- Use the engine's normal console close key to return to gameplay.

The engine continues to own console rendering, keyboard input, field editing, history, scrollback,
and the full-console transition. Open-IW5 changes only the retail Multiplayer restrictions and
the destination used when a command is submitted.

## What Open-IW5 changes

The retail PC Multiplayer executable already contains a COD console, but its key-event path treats
it as a remote console: it checks sv_allowClientConsole and cl_enableRCon, can be blocked by
monkeytoy, prepends "rcon " to the input field, and sends Enter to the RCon sender.

After the MP client image has been reconstructed and initialized, Open-IW5 applies these small
patches to the client image:

| Address | Change |
|---|---|
| 0x48D45C | Skip the sv_allowClientConsole / cl_enableRCon gate |
| 0x48D1C6 | Skip the monkeytoy console restriction |
| 0x486141, 0x486725, 0x486764 | Point native field initializers at the empty end of the "rcon " literal |
| 0x48CFD9 | Redirect native Enter from RCon sending to command::execute, which queues through Cbuf_AddText |

These are MP client addresses, not offsets to patch in the on-disk dedicated-server executable.
The executable used as the reconstruction base is verified by SHA-256 in
src/loader/binary_loader.cpp; the embedded MP delta reconstructs the client before
game::initialize and module_loader::post_load applies these patches.

## Validation

A successful build proves compilation only. Runtime validation is still required on a real MW3 MP
installation:

1. Open the drop-down console with tilde.
2. Type "echo open-iw5-native-console-test" and press Enter. Confirm it executes locally rather than being sent as an RCon request.
3. Open the full console with Shift+tilde; confirm the engine's native output view appears.
4. Close and reopen the console. Confirm the input field starts empty (without "rcon ").
5. Confirm normal gameplay input is restored after closing the console.

## Reference

The patch points and retail behavior were cross-checked against the MIT-licensed
V3nilla/IW5v implementation, whose binary loader checks the same dedicated-server SHA-256 as
Open-IW5. The implementation here is adapted to Open-IW5's existing command::execute API; it
does not copy that project's custom autocomplete or drawing code.
