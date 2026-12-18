# Open-IW5

[![CI](https://github.com/2kfi/open-iw5/actions/workflows/ci.yml/badge.svg)](https://github.com/2kfi/open-iw5/actions/workflows/ci.yml)
[![License](https://img.shields.io/github/license/2kfi/open-iw5.svg)](LICENSE)

Open source MW3 singleplayer and multiplayer client. Requires the MW3 dedicated server files.
This is an experimental, Windows-only **32-bit (Win32)** client.

This fork adds a local startup configuration layer: launcher-free mode selection, dvars,
console commands, game paths, gametype selection, server connection settings, and a configurable
master-server endpoint. Configuration is optional; without a config file the client retains its
default startup behavior.

## Downloads

- **Windows x86 release:** [GitHub Releases](https://github.com/2kfi/open-iw5/releases)
- **CI build artifact:** open the latest [successful CI run](https://github.com/2kfi/open-iw5/actions/workflows/ci.yml)
  and download `open-iw5-client-win32`.

The release ZIP contains `open-iw5.exe`, the sample `iw5-client.ini`, the documentation, this
README, and the license. The release is built for Windows x86 only; no Linux or macOS client is
published.

## Build and test

The GitHub Actions CI builds the Release/Win32 client with the bundled Premake generator, builds
and runs `open-iw5-config-tests.exe`, and uploads a ZIP artifact. For a local MSVC build, follow
[the Windows build runbook](docs/BUILD_WINDOWS.md).

Portable tests can also be run on Linux/macOS with:

```bash
./tests/run_tests.sh
```

## Documentation
- [In-game console](docs/INGAME_CONSOLE.md)

- [Configuration reference](docs/CONFIG.md)
- [Windows build runbook](docs/BUILD_WINDOWS.md)
- [Feature and verification status](docs/STATUS.md)
- [Test gates](docs/GATES.md)
- [Singleplayer, Special Ops, and campaign notes](docs/SP.md)
- [Special Ops co-op over a local LAN](docs/COOP.md)

The project is experimental. CI verifies compilation and the configuration test suite; it does not
replace testing with the required game files in a Windows runtime.

[Download MW3](https://steamdb.info/app/42750/)
