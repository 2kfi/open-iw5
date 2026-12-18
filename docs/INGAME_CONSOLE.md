# In-game console overlay

Open-IW5 includes an experimental in-game console overlay for the Win32 game window.

## Controls

- Press the grave / tilde key (VK_OEM_3) to open or close the overlay.
- Press Escape to close it.
- Type an engine command and press Enter to queue it through the game's command buffer.
- Use Up / Down for command history.
- Use Page Up / Page Down to scroll captured engine output.
- Use Ctrl+C to clear the current input line.

The overlay is drawn over the game viewport and does not take keyboard focus. Input is captured by
subclassing the game window procedure, while commands are passed to the engine through the same
command buffer used by the client's startup configuration.

## Scope and limitations

This is an independent Win32 overlay, not a port of another client's renderer or engine patches.
It captures output sent through the engine's Conbuf_AppendText entry point. Output written through
other logging paths may not appear.

The overlay requires a visible game window on the process's main UI thread. Exclusive fullscreen,
unusual window/input implementations, or a game build that does not deliver ordinary
WM_KEYDOWN / WM_CHAR messages may prevent it from appearing or receiving input. Run in windowed
or borderless mode for the first runtime test.

This implementation does not add autocomplete, dvar completion, color-code rendering, persistent
scrollback, or a native Direct3D console renderer. It is an experimental first implementation and
must be runtime-tested in both Singleplayer and Multiplayer before being treated as stable.

## Runtime verification

1. Start Multiplayer and wait until the game window is visible.
2. Press tilde, enter the command "echo open-iw5-console-test", and confirm its output appears.
3. Close with Escape, reopen it, and verify command history and scrollback.
4. Repeat in Singleplayer. The implementation uses the same engine command buffer, but its input
   and render behavior still needs an in-game test.
5. Resize the game window, minimize it, restore it, and switch focus to another application.
   The overlay should track the viewport and hide while the game is not foreground.

A successful CI build proves compilation only; it does not prove input delivery or in-game rendering.
