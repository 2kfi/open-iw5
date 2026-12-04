# Windows build runbook

The quickest route is the GitHub Actions workflow: push a branch to `2kfi/open-iw5` and download the
`open-iw5-client-win32` artifact. It builds the client with MSVC, builds and runs
`open-iw5-config-tests.exe`, and packages the binary with the sample configuration and the
documentation. The first green run is
`https://github.com/2kfi/open-iw5/actions/runs/47289946423`.

For a local build, see below.

The client is a 32-bit Windows program built with MSVC. This runbook is written from the checked-in
`premake5.lua`, `generate.bat` and loader sources. **None of it was executed in this workspace**:
there is no Windows runtime, no MSVC and no Wine here, so treat every step as unverified until you
run it. The portable configuration parser is the only part covered by tests today.

## 1. Prerequisites

- Windows 10 or 11, x64 host.
- Visual Studio 2022 (Community is fine) with the **Desktop development with C++** workload.
  That workload must include:
  - MSVC v143 x86/x64 build tools (the project is `architecture "x86"` / `platforms "Win32"`),
  - a Windows 10 or 11 SDK,
  - the C++ CMake/Windows tooling is **not** required; premake generates a `.sln` directly.
- Git for Windows, with submodule support.
- Roughly 2–3 GB free for the Visual Studio build plus the submodule checkouts.

Verify the toolchain in a **Developer Command Prompt for VS 2022** (or any shell after running
`vcvars32.bat`):

```bat
where cl
where msbuild
cl
```

`cl` must report `x86` (Hostx86 or x64-hosted x86 target both work). `msbuild` must resolve to the
VS 2022 MSBuild, not an old .NET Framework copy.

## 2. Get the sources and dependencies

```bat
cd open-iw5-fork
git submodule update --init --recursive
```

The `deps/` submodules are required: premake loads `deps/premake/*.lua` before it can generate the
solution, and the projects link libtomcrypt, libtommath, zlib, zstd, GSL, rapidjson, udis86,
minhook, HDiffPatch, discord-rpc and gsc-tool. An empty `deps/premake` directory means the
submodules were not initialized.

Upstream's `generate.bat` runs this step for you:

```bat
generate.bat
```

## 3. Generate the solution

```bat
tools\premake5.exe vs2022
```

`generate.bat` is equivalent to `git submodule update --init --recursive` followed by
`tools\premake5 %* vs2022`. The checked-in `tools/premake5.exe` reports **5.0.0-beta2**; the
project scripts are written for that pinned copy. Generation writes `build\open-iw5.sln` and the
per-project `.vcxproj` files.

### The premake flag mismatch

If you generate with a **newer** premake (5.0.0-beta8 and later were tested here), generation stops
with:

```
Error: invalid value 'FatalCompileWarnings' for flags
   @.../open-iw5-fork/premake5.lua(75)
```

`FatalCompileWarnings` is the legacy spelling of the warnings-as-errors flag. The project scripts
target the bundled beta2; newer premake (beta8 was tested here) rejects the flag. Two supported
fixes:

1. **Use the bundled generator** (recommended; `generate.bat` uses it):
   `tools\premake5.exe vs2022`.
2. **Stay on the newer premake** and change the Release filter in `premake5.lua`:

   ```lua
   filter "configurations:Release"
       optimize "Size"
       buildoptions {"/Os"}
       defines {"NDEBUG"}
       fatalwarnings "All"
   filter {}
   ```

   Do not apply this patch and then generate with beta2: beta2 does not have the
   `fatalwarnings` API. Either way, keep warnings-as-errors for Release; dropping it to make the
   generator run would hide exactly the warnings this project expects to be clean.

The same mismatch blocks the added `open-iw5-config-tests` project only in the sense that the whole
workspace fails to generate; the project itself has no special premake requirements.

## 4. Build

In Visual Studio: open `build\open-iw5.sln`, select **Release** and **Win32**, build the solution.
From a Developer Command Prompt:

```bat
msbuild build\open-iw5.sln /m /p:Configuration=Release /p:Platform=Win32
```

Outputs (see `targetdir` in `premake5.lua`):

```
build\bin\Win32\Release\open-iw5.exe
build\bin\Win32\Release\open-iw5-config-tests.exe
build\bin\Win32\Release\*.pdb
```

Build **Win32**, not x64. The loader copies engine sections into a 32-bit image and uses
`__readfsdword`; an x64 build will not run.

Release is the configuration to validate: the workspace enables `FatalCompileWarnings` there, so
any warning in the configuration code or the test project fails the build. Debug builds are useful
for symbols but do not enforce that.

## 5. Run the configuration parser tests

```bat
cd <repo root>
build\bin\Win32\Release\open-iw5-config-tests.exe
```

Expected output:

```
client_config tests: all checks passed
```

Run it **from the repository root**: one test loads `config/iw5-client.ini` relative to the working
directory. The test binary has no Windows-specific dependencies and the same source also builds on
Linux with `tests/run_tests.sh`.

## 6. Prepare a runtime folder

The loader reads `iw5mp_server.exe` from the **current working directory** (not from the executable
folder) and verifies its SHA-256:

```
f271c305117b79242e254e9f64bd5aa2993cac8e57975243ebd44cd576418d20
```

So run the client with the working directory set to an MW3 dedicated-server install that contains:

```
iw5mp_server.exe        (the hash above, or the client refuses to start)
zone\                   (base game data the engine mounts)
main\                   (as shipped with the dedicated server files)
open-iw5.exe
iw5-client.ini          (optional; next to the exe, or use -config=<path>)
```

open-iw5 hooks the engine's default install path to the current working directory, so the folder
you start in is also the default `fs_basepath`. A wrong hash produces
`Your iw5mp_server.exe is incompatible with this client.`; a missing file produces
`Unable to load iw5mp_server.exe`.

## 7. Smoke-test the configuration

```bat
open-iw5.exe -multiplayer -config=iw5-client.ini
```

- `-multiplayer` and `-singleplayer` bypass the HTML launcher.
- Without them, `[client] mode` in the config bypasses it; `mode = ask` still shows the launcher.
- `[dvars]` and `[commands]` are queued after modules load. Check the console for
  `Queued N config command(s)` and the value of a harmless dvar you set.
- `[paths]` restarts the host once with `+set fs_basepath ... +set fs_game ...`. The parent exits
  and the child inherits `IW5_CLIENT_PATHS_FORWARDED=1`. If you see two processes briefly, that is
  expected; if `CreateProcess` fails you get an error dialog instead of a half-configured client.

To confirm the filesystem actually moved, use open-iw5's own console command:

```
path
```

It prints `Current search path:` with each mounted directory and iwd, including the `fs_game`
folder. That is the real check for mod mounting; a correct dvar value alone is not enough.

## 8. Troubleshooting

| Symptom | Cause | Fix |
| --- | --- | --- |
| `invalid value 'FatalCompileWarnings' for flags` | Newer premake than the pinned beta2 | Use `tools\premake5.exe`, or apply the `fatalwarnings` patch from section 3 |
| Generation fails or reports missing dependency files | Submodules not initialized | `git submodule update --init --recursive` |
| `Unable to load iw5mp_server.exe` | Wrong working directory | Start the client from the folder containing the dedicated server |
| `Your iw5mp_server.exe is incompatible with this client.` | Hash mismatch (wrong build/version) | Use the dedicated server matching `f271c305...` |
| `Unable to load binary into memory` | Engine image failed to map, often a mismatched or corrupted `iw5mp_server.exe` | Re-check the file and hash |
| `TLS payload is at offset ...` | Host/engine TLS layout mismatch | Build the client with the pinned toolchain instead of mixing binaries |
| Build fails with 64-bit errors | x64 configuration selected | Select **Win32** / `Platform=Win32` |
| `open-iw5-config-tests.exe` cannot find `config/iw5-client.ini` | Wrong working directory | Run from the repo root |
| Client is quarantined by antivirus | It maps and patches an executable in memory | Build and run from a development folder you control; do not disable protections globally |

## 9. What this runbook cannot tell you

The following remain unverified because they need a running game:

- whether the engine honours the forwarded `+set fs_basepath/fs_game` arguments (the mechanism is
  inferred from the engine's `GetCommandLineA` import and open-iw5's in-process mapping),
- whether the queued `[dvars]`/`[commands]` run early enough for your use case,
- whether a given mod folder mounts correctly (use `path` to check).

Record the outcome of those three checks in `docs/CONFIG.md` when you run them, so the evidence
class moves from inferred to observed.
