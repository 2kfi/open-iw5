# Native Multiplayer in-game console

**Status: incomplete investigation branch. Do not merge or treat this as a working console implementation.**

The old Win32/GDI overlay has been removed from this branch because it is not the correct architecture. The reference `iw5-mod.exe` contains an `mp_ingame_console` module that integrates with the Multiplayer engine's native console path.

## What is confirmed

The supplied `iw5-mod.exe` and `iw5mp_server.exe` match the binary inputs used by Open-IW5:

- The server executable's SHA-256 matches the base hash checked by `binary_loader.cpp`.
- The MP delta extracted from `iw5-mod.exe` is byte-for-byte identical to `src/resources/iw5mp.exe.diff` (Git blob SHA-1 `8d74a18f2a75503fa7f1b0ab0dba7ab629ad48bc`).
- The reference module applies two six-byte NOP patches at `0x48D466` and `0x48D475`.
- It also installs seven hooks in the reconstructed MP client image. The observed targets are `0x49256B`, `0x48D495`, `0x48D1EF`, `0x5558D1`, `0x48D42F`, `0x4978D5`, and `0x48D29A`.

Static analysis indicates that those hooks cover console initialization/state, key routing and key transitions, console-field editing, and the draw path. The key editor handles command submission, autocomplete, history, and scrolling. The native draw path is reused when the console key catcher is active.

## What this branch currently does

The current code applies only the two six-byte NOP patches at `0x48D466` and `0x48D475`, and only in Multiplayer, after the reconstructed MP client image has been loaded.

**It does not yet port the seven hooks.** Therefore, this branch does not establish that tilde opens a usable console, that typed input reaches the field, or that Shift+tilde opens the full console. Do not merge it as a completed fix.

## Remaining implementation

1. Port the native console-state and key-catcher integration.
2. Port the key-event routing and console-field handling, including Enter, autocomplete, history, and scrolling.
3. Port the native draw-path integration.
4. Reproduce the Shift+tilde/full-console transition.
5. Verify all hook signatures, displaced instructions, calling conventions, and lifecycle ordering against the reconstructed MP image.
6. Runtime-test in the actual game. CI compilation and portable tests are not sufficient.

The addresses above belong to the reconstructed Multiplayer **client** image. They must not be patched into the on-disk dedicated-server executable directly. The patch stage runs after `load_binary()` and `game::initialize()`.
