# Native Multiplayer in-game console

Open-IW5 uses the Call of Duty engine's existing native Multiplayer console. There is no
separate in-game overlay or replacement text field.

## Controls and feedback

- Press grave / tilde (`~`) to open the native drop-down console.
- Press Shift+tilde to open the native full console.
- Type a command and press Enter to execute it through the game's local command buffer.
- Press Tab to complete the current command or dvar name.
- Press Tab repeatedly to cycle through matches; use Shift+Tab to cycle backwards.
- The hint box under the input field lists matching commands and dvars. For a dvar it also shows
  its current value, default value, optional latched value, and domain.
- Submitted command lines are echoed to the companion console/log for visibility. The companion
  console is an output window; the command is still executed once by the game's command system.
- Open-IW5 registers an `echo` command that prints its arguments to the companion console/log.

The engine continues to own rendering, keyboard input, field editing, history, scrollback, and
the full-console transition.

## Multiplayer implementation

The retail MW3 Multiplayer executable contains a native console but treats it as a remote console:
it checks `sv_allowClientConsole` and `cl_enableRCon`, can be blocked by `monkeytoy`, starts the
input field with `rcon `, sends Enter to the RCon sender, and has its command/dvar completion and
hint drawing paths compiled out.

Open-IW5 changes those behaviors in the reconstructed MP client image:

| Address | Change |
|---|---|
| 0x48D45C | Skip the `sv_allowClientConsole` / `cl_enableRCon` gate |
| 0x48D1C6 | Skip the `monkeytoy` console restriction |
| 0x486141, 0x486725, 0x486764 | Point native field initializers at the empty end of the `rcon ` literal |
| 0x48CFD9 | Route Enter to Open-IW5's local command buffer and echo the submitted line to the companion console |
| 0x488293, 0x4882E1 | Restore the native command/dvar hint box |
| 0x48D42F | Restore Tab completion and Shift+Tab reverse cycling |

The autocomplete and hint implementation uses the native command and dvar registries. It does not
maintain a separate list, so commands and dvars registered by the game or Open-IW5 can be matched.

These are MP client addresses, not offsets to patch in the on-disk dedicated-server executable.
The executable base is verified by SHA-256 in `src/loader/binary_loader.cpp`; the embedded MP delta
reconstructs the client before `game::initialize` and `module_loader::post_load` applies the hooks.

## Single-player scope

This module intentionally returns unless `game::is_mp()` is true. The addresses above belong to
the reconstructed Multiplayer client and must not be reused in Single Player. SP console support
requires identifying and validating the separate SP console/key-input paths first; it is not part
of this Multiplayer implementation.

## Runtime validation

A successful build proves compilation only. Test on a real MW3 Multiplayer installation:

1. Open the drop-down console with tilde and confirm the input starts empty.
2. Type a partial command such as `map mp_`; confirm the hint list appears and narrows.
3. Press Tab to complete the common prefix, then again to cycle; use Shift+Tab to reverse.
4. Type a dvar name such as `cg_fov`; confirm the hint box shows its value and domain.
5. Enter `echo open-iw5-console-test`; confirm the submitted line and its output appear in the companion console/log.
6. Open the full console with Shift+tilde, then close and reopen the console.
7. Confirm normal gameplay input is restored after closing the console.

## Reference

The native autocomplete, completion cycling, and hint-box behavior are adapted from the
MIT-licensed V3nilla/IW5v implementation, checked against the same Multiplayer binary base hash.
The command submission remains adapted to Open-IW5's existing `command::execute` API.


## Third-party license notice

The autocomplete and hint-box portions are adapted from V3nilla/IW5v.

MIT License

Copyright (c) 2019 Maurice Heumann

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
