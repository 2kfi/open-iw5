# Startup crash diagnostics

Open-IW5 writes an independent startup trace before the game engine is loaded. This is separate
from the engine's `console_sp.log` / `console_mp.log`, which are initialized later and may not
exist when startup crashes early.

## Output files

The diagnostic paths are relative to the directory containing `open-iw5.exe`:

- `logs/open-iw5-startup.log` — timestamped startup stages, launch context, executable hash
  validation, embedded delta sizes, and PE loader phases.
- `minidumps/open-iw5-<mode>-<pid>-<timestamp>.dmp` — a Windows minidump written when the
  process reaches Open-IW5's unhandled-exception filter.

The log records the process working directory and command line. This matters because
`iw5mp_server.exe` is loaded from the **working directory**, while the diagnostic files are
written beside `open-iw5.exe`.

## Reading the last stage

The final `Stage:` entry in the startup log is the last startup phase entered. Important phases
include:

- `verify_tls`, `module_post_start`, `load_config`, and `launcher_ui`
- `binary_read_base_executable`, `binary_load_embedded_sp_delta` /
  `binary_load_embedded_mp_delta`, `binary_decompress_embedded_delta`, and
  `binary_apply_embedded_delta`
- `pe_map_engine_sections`, `pe_resolve_engine_imports`, `pe_copy_engine_tls`, and
  `pe_finalize_host_image`
- `game_initialize`, `module_post_load`, `apply_client_config`, and
  `engine_entry_point`

These markers narrow the failure region; they do not by themselves prove the faulting instruction.
Use the minidump in WinDbg to inspect the exception code/address, faulting module, registers and
stack. Match the dump to the corresponding process ID and timestamp in the log.

## Sharing a crash report

For a useful report, provide the matching startup log and Open-IW5 minidump, and state whether the
launch was Singleplayer or Multiplayer. The minidump can contain process memory, including data
unrelated to the crash. Review it and share it only with a trusted recipient.

A minidump from `iw5-mod.exe` is not an Open-IW5 crash dump. It may help as a comparison point, but
it cannot identify the faulting instruction in an `open-iw5.exe` process.

## Limitations

The crash handler uses Windows' unhandled-exception filter and Debug Help library. It is best-effort:
a later exception handler installed by the engine or another component may supersede it. C++ startup
exceptions caught by Open-IW5 are written to the startup log, but are not treated as access violations
and do not automatically produce a minidump.


## Runtime performance and shutdown tracing

The startup log also records runtime lifecycle events after the engine entry point is called.
Each line includes the process ID and thread ID so the main thread can be distinguished from
the scheduler and console workers.

The scheduler reports a pipeline when one invocation takes at least 50 ms for the main or
renderer pipeline, or 100 ms for the server or asynchronous pipeline. Reports are rate-limited
to one per pipeline every five seconds to avoid turning a sustained slowdown into excessive
disk I/O. These records are diagnostic thresholds, not proof that the scheduler caused a hitch.

During shutdown, the log records entry into the ExitProcess hook, each module teardown callback,
scheduler-worker stop/join, console-runner cancellation/join, and return from the engine entry
point when that path is used. A missing marker narrows down which shutdown path was not reached.
