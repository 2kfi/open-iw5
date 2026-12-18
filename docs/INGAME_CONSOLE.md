# Native in-game console

Open-IW5 uses the Multiplayer engine's native Call of Duty console. It does not draw a separate
Win32 overlay or capture text through a second input widget.

## Controls

- Press tilde (`~`) to open the native in-game console.
- Press Shift+tilde (`Shift+~`) to open the full console.
- Enter commands using the engine's normal console field and submit them with Enter.
- Use the game's normal console close key to return to gameplay.

The renderer, text field, keyboard handling, command history, and command execution are owned by
the game engine. Open-IW5 only applies the two Multiplayer input patches required to expose this
existing path.

## Implementation

The Multiplayer executable is reconstructed from the verified `iw5mp_server.exe` base plus the
embedded Multiplayer delta. After the reconstructed engine has been mapped and initialized,
`mp_ingame_console::post_load` applies the same two six-byte NOP patches used by the reference
`iw5-mod.exe` implementation:

- `0x48D466` — six bytes
- `0x48D475` — six bytes

These addresses target the reconstructed Multiplayer **client** image. They must not be applied to
the on-disk dedicated-server executable directly. The patch runs from `module_loader::post_load`,
after `load_binary()` and `game::initialize()`.

The separate Windows diagnostic console in `src/module/console.cpp` remains independent. It
continues to collect process logs; it is not the in-game console.

This patch is Multiplayer-specific. It does not apply Multiplayer offsets to the Singleplayer
engine image.

## Runtime verification

A successful CI build proves compilation only. Verify the native console in a real Multiplayer
session:

1. Start Multiplayer and wait until the game is interactive.
2. Press tilde and confirm the engine's native console appears.
3. Type `echo open-iw5-native-console-test`, press Enter, and confirm the command executes.
4. Close the console and reopen it with Shift+tilde; confirm the full console opens.
5. Confirm text input works in both console modes and that returning to gameplay restores normal
   keyboard input.

