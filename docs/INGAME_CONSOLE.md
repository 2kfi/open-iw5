# Native MW3 in-game console

Open-IW5 keeps the Call of Duty engine's own console and keyboard path. There is no replacement
hotkey, separate in-game overlay, or replacement text field.

## Controls and feedback

- Press the grave / tilde key (`~`, normally the key below Esc) to open the native drop-down console.
- Press Shift+tilde to open the native full console.

The key is still handled by the game's native key-event path. Open-IW5 removes the retail
Multiplayer RCon and `monkeytoy` policy blocks; it does not intercept Windows keyboard messages or
bind a different key.
- Type a command and press Enter to execute it through the game's local command buffer.
- Press Tab to complete the current command or dvar name.
- Press Tab repeatedly to cycle through matches; use Shift+Tab to cycle backwards.
- The hint box under the input field lists matching commands and dvars. For a dvar it also shows
  its current value, default value, optional latched value, and domain.
- Messages routed through the MP client's native `CL_ConsolePrint` path—including command
  output—are mirrored to the companion console/log. Submitted command lines, dvar queries,
  unknown-command feedback, and the Open-IW5 `echo` command use that same path. The companion
  window is an output surface, not a second command interpreter; each submitted command is executed
  only once.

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
| 0x487B00 | Detour native `CL_ConsolePrint` and mirror its output to the companion console/log |

The autocomplete and hint implementation uses the native command and dvar registries. It does not
maintain a separate list, so commands and dvars registered by the game or Open-IW5 can be matched.

These are MP client addresses, not offsets to patch in the on-disk dedicated-server executable.
The executable base is verified by SHA-256 in `src/loader/binary_loader.cpp`; the embedded MP delta
reconstructs the client before `game::initialize` and `module_loader::post_load` applies the hooks.

## Single-player scope

SP uses a different reconstructed executable image, so none of the Multiplayer hook addresses above
are applied to it. This PR intentionally does **not** claim native SP console support. The stock PC
SP image does not expose the same verified console path as MP: an independent reverse-engineering
audit of the MW3 PC `iw5sp.exe` reports no `toggleconsole` string, no dedicated backtick/tilde
toggle handling, and a binary-wide scan finding no reads of the registered `monkeytoy` dvar.
See the external [SP console investigation](https://github.com/k8se10/MW32011NCP/blob/main/re_notes/known_issues.md#L318-L348).

That audit is independent research, not a hash-matched analysis of this repository's reconstructed
SP image, so it is a strong lead rather than final binary-identity proof. The practical conclusion
is still clear: toggling `developer` or `monkeytoy` is not a demonstrated SP fix. Open-IW5 logs
that SP console support is not implemented and does not install MP patches. Native SP support
requires a separate investigation and port of the missing input, command, and rendering path.

## Runtime validation

A successful build proves compilation only. Test on real MW3 installations:

1. In MP, open the drop-down console with tilde and confirm the input starts empty.
2. Type a partial command such as `map mp_`; confirm the hint list appears and narrows.
3. Press Tab to complete the common prefix, then again to cycle; use Shift+Tab to reverse.
4. Type `cg_fov` by itself; confirm the dvar value appears. Enter a nonexistent command and confirm `Unknown command` appears.
5. Enter `echo open-iw5-console-test`; confirm the line and output appear in the companion console/log.
6. Open the full console with Shift+tilde, then close and reopen the console.
7. SP native console support is not implemented by this PR. Confirm the diagnostic states that no MP patches were applied; do not treat SP as supported until its separate native-console port is complete.
8. Confirm normal gameplay input is restored after closing the console.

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
