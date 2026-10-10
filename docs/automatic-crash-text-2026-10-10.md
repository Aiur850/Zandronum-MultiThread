# Automatic Windows crash text

The Windows executable now automatically creates a text report beside itself
when its unhandled Windows exception handler runs, or when the outer client/
server startup loop catches a fatal engine error. No setting, profiling command
or continuously enabled logfile is required. Normal startup, hosting, playing
and shutdown do not create a report.

The filename is `zandronum-crash-YYYYMMDD-HHMMSS-PID-N.txt`, using UTC time,
the process ID and a collision suffix. Existing files are never overwritten.
The directory is derived from the executable, independent of Doomseeker's
working directory. The executable directory must be writable.

Reports include the runtime compatibility version, source-build identifier,
compile timestamp, process/thread IDs and executable load address. Fatal engine
errors include the actual error message. Windows exceptions include the code,
parameters, fault address/allocation offset and x64 instruction/stack registers.
The existing detailed Windows report (module list, registers, call trace and
stack data) is appended when its collection completes. The basic report is
flushed and closed first, before crash collection or shutdown can fail again.
Automatic text is independent of the old `crashlogs` and `crashlog_dir` options;
the old crash dialog/archive behavior is preserved.

No network protocol, sound library, game data or personal configuration change
is needed. Give the other player the updated executable, and have them send the
resulting text file after reproducing the failure. Keep the matching executable
and PDB locally for address-to-source analysis; the friend does not need the PDB
to generate the report.

## Limits

This is best-effort in-process reporting, not a recorder that survives every
possible failure. Windows loader failures before the program starts (for example
a missing required DLL), forced process termination, power loss, fail-fast paths
that bypass the exception handler, or sufficiently damaged/exhausted process
state may produce no report. A protected/read-only executable directory also
prevents creation. Fatal errors retain the existing error pane after saving;
the user may close that pane normally.

## Implementation and verification

- `i_main.cpp`: save before fatal cleanup; save immediately on unhandled
  exceptions. Use an interlocked first-crash guard so concurrent failing threads
  do not enter the old collector together. Handle failure to allocate the old
  custom-information buffer without dereferencing null.
- `i_crash.cpp`: bounded formatting, direct Windows file writes, exclusive file
  creation, early flush, and append the existing report without consuming its
  current file position. No new logger thread or game-loop work.
- CMake: reuse the existing source revision definition for the crash reporter;
  preserve `3.3-alpha-r260112-1855` protocol compatibility.
- `tools/test-crash-text.py`: isolated server runs, broadcasts disabled, separate
  launch directory and temporary configurations. Normal quit generated no file;
  deliberate engine error, access violation and missing PK3 each generated one
  report beside the executable. Access violation included the detailed call
  trace. All cases passed with `crashlogs 0`.
- Normal and detailed profiling Windows x64 C++26 builds completed.

GitNexus identified the Windows crash/startup paths. Its missing edges for OS
callbacks and the server thread entry point were verified against
`SetUnhandledExceptionFilter`, `CreateThread`, and the source catch sites.
No empty graph walk was taken as proof that those entry points are unused.
