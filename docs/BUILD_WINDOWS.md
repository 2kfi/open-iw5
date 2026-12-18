# Windows build runbook

## Release identifiers

`RELEASE_VERSION` and the manual Release workflow's `version` input are **strings**, not
integers and not restricted to numeric semantic versions. Examples include `1.3.7`,
`PR1-2.0.0`, `v2.1.0-rc.1+build.12`, and `nightly_2026.12.18`.

The identifier is used as the Git tag, GitHub Release name, and part of the ZIP/checksum
filenames. To keep those uses safe, it must be a single 1–128 character tag component: start
with an ASCII letter or digit, then use only letters, digits, `.`, `_`, `+`, or `-`.
The validator also checks Git's tag-ref rules. It trims surrounding whitespace and rejects
slashes, spaces, empty values, and invalid Git ref names.


The GitHub Actions CI workflow is the quickest reproducible build: it uses the checked-in
`tools/premake5.exe`, builds the Release/Win32 client, builds and runs
`open-iw5-config-tests.exe`, and uploads the `open-iw5-client-win32` ZIP artifact. See the
[CI workflow](https://github.com/2kfi/open-iw5/actions/workflows/ci.yml) and
[recent runs](https://github.com/2kfi/open-iw5/actions/workflows/ci.yml).

The client is a 32-bit Windows program built with MSVC. The current CI pipeline has successfully
compiled the client and run its config tests on Windows. That does **not** verify behavior inside a
running game: the MW3 engine/server files are not included, and runtime smoke tests remain a
separate step.

For a local build, see below.

## 1. Prerequisites

- Windows 10 or 11, x64 host.
- Visual Studio 2022 (Community is fine) with the **Desktop development with C++** workload.
  That workload must include:
  - MSVC v143 x86/x64 build tools (the project is `architecture "x86"` / `platforms "Win32"`),
  - a Windows 10 or 11 SDK.
- Git for Windows, with submodule support.
- Roughly 2–3 GB free for the Visual Studio build plus the submodule checkouts.

Verify the toolchain in a **Developer Command Prompt for VS 2022** (or any shell after running
`vcvars32.bat`):

```bat
where cl
where msbuild
cl
```

`cl` must report an x86 target (an x64-hosted x86 compiler is fine). `msbuild` must resolve to
the VS 2022 MSBuild.

## 2. Get the sources and dependencies

```bat
git clone https://github.com/2kfi/open-iw5.git
cd open-iw5
git submodule update --init --recursive
```

The `deps/` submodules are required: Premake loads `deps/premake/*.lua` before it can generate
the solution, and the projects link the vendored dependencies. An empty `deps/premake` directory
means the submodules were not initialized.

## 3. Generate the solution

```bat
tools\premake5.exe vs2022
```

The checked-in `tools/premake5.exe` is pinned to **5.0.0-beta2**. The project scripts use the
legacy `FatalCompileWarnings` flag accepted by that version; newer Premake versions (including
5.0.0-beta8) reject it.

Use the bundled generator rather than silently removing warnings-as-errors. If you deliberately
move to a newer Premake release, update the Release filter in `premake5.lua` to the equivalent
`fatalwarnings "All"` setting and validate generation and the full build.

## 4. Build

From a Developer Command Prompt:

```bat
msbuild build\open-iw5.sln /m /p:Configuration=Release /p:Platform=Win32
```

Outputs:

```
build\bin\Win32\Release\open-iw5.exe
build\bin\Win32\Release\open-iw5-config-tests.exe
build\bin\Win32\Release\*.pdb
```

Build **Win32**, not x64. The loader maps a 32-bit engine image and uses x86-specific facilities;
an x64 build will not run.

## 5. Run the configuration tests

Run from the repository root, because one test reads the sample config relative to the working
directory:

```bat
build\bin\Win32\Release\open-iw5-config-tests.exe
```

Expected output:

```
client_config tests: all checks passed
```

The portable test sources can also be compiled and run on Linux/macOS:

```bash
./tests/run_tests.sh
```

## 6. Prepare a runtime folder

The loader reads `iw5mp_server.exe` from the **current working directory** (not necessarily the
executable folder) and verifies its SHA-256:

```
f271c305117b79242e254e9f64bd5aa2993cac8e57975243ebd44cd576418d20
```

Run the client with its working directory set to an MW3 dedicated-server installation containing
the matching server executable and the game data directories. The engine's default install path is
hooked to the current working directory.

## 7. Smoke-test configuration in game

With the required game files in place:

```bat
open-iw5.exe -multiplayer -config=iw5-client.ini
```

- `-multiplayer` and `-singleplayer` bypass the HTML launcher.
- Without those flags, `[client] mode` can select the startup mode; `mode = ask` leaves the
  choice to the launcher.
- Check the console for queued dvar/command messages.
- For `[paths]`, use the engine's `path` command to verify that the expected game/mod directory
  is actually mounted. A correct dvar value alone is not sufficient proof.

The path-forwarding, command timing, external Steam API integration, and actual game startup still
need runtime verification with the matching game files.

For startup failures, see [the startup diagnostics guide](DIAGNOSTICS.md). The client writes
`logs/open-iw5-startup.log` and attempts to write its own minidump under `minidumps/` when an
unhandled exception reaches its exception filter.

## 8. Troubleshooting

| Symptom | Cause | Fix |
| --- | --- | --- |
| `invalid value 'FatalCompileWarnings' for flags` | Newer Premake than the pinned beta2 | Use `tools\premake5.exe`; if upgrading Premake, update the Release filter deliberately |
| Generation reports missing dependency files | Submodules not initialized | `git submodule update --init --recursive` |
| `Unable to load iw5mp_server.exe` | Wrong working directory or missing file | Start from a folder containing the required dedicated-server files |
| `Your iw5mp_server.exe is incompatible with this client.` | Server executable hash mismatch | Use the matching server build documented above |
| `open-iw5-config-tests.exe` cannot find `config/iw5-client.ini` | Wrong working directory | Run the test binary from the repository root |
| Build fails with 64-bit errors | x64 configuration selected | Select **Win32** / `Platform=Win32` |

Do not disable system protections globally to work around a quarantine warning. Review the build and
only run binaries you trust.

## 9. Verification boundary

CI confirms that the Windows client and config-test target compile and that the config tests pass.
It does not launch the game. Record the results of runtime checks in `docs/STATUS.md` before
marking game-dependent behavior as confirmed.
