# Windows borderless fullscreen

Select **Options > Set video mode > Display mode > Borderless fullscreen**.
The choices are Windowed, Fullscreen (exclusive), and Borderless fullscreen.
Console equivalent: `vid_displaymode 0`, `1`, or `2`, respectively.
The existing archived `fullscreen` setting and new archived `vid_borderless`
preference persist the selection. Alt-Enter retains the existing fullscreen
toggle and honors the borderless preference. Choosing exclusive fullscreen
clears that preference; choosing Windowed preserves it.

Borderless uses the selected adapter's native desktop dimensions and a
non-topmost popup window with windowed graphics presentation. On the test
desktop this is 3840x2160, even if the preceding window was 1920x1080.
Rendering more pixels can reduce FPS. No performance improvement is claimed.

Gamma, brightness, and contrast menu sliders are disabled while borderless
is active. Their saved values are retained for other modes. Borderless GL/
Vulkan frames do not acquire or write desktop gamma ramps; software gamma
is neutral. Existing exclusive resources and gamma ownership are released
before entering borderless. No PK3 or FMOD DLL modification is required.

## Validation

- Clang-cl C++26 x64 normal and detailed profiling builds completed.
- `tools/test-borderless-window.py`: software/D3D9, OpenGL and Vulkan passed
  native desktop bounds, popup/no-caption/non-topmost style, gamma isolation,
  exact 1280x720 client-size restoration, return to borderless, normal exit,
  desktop gamma restoration and original-INI preservation checks.
- Commands changing gamma/brightness/contrast during borderless did not change
  the desktop gamma checksum. Ordinary OpenGL/Vulkan windowed mode retained
  its existing gamma behavior and restored the baseline on return/exit.
- Captured Vulkan menu screenshots show the three-way display mode selector
  and disabled gamma/brightness/contrast labels. Menu tests used separate
  processes, terminated after completed screenshot writes because the open
  single-player menu pauses the scripted wait sequence.
- January compatibility: new server with January client, and January server
  with new software/OpenGL/Vulkan clients authenticated and received snapshots.
- Packet worker regression: 1,000 datagrams, serial/worker byte-identical in
  order, reconfiguration and orderly shutdown passed.
- Tests used isolated copied INIs and enabled audio with muted process output.
  The personal INI was not edited.

Initial checks exposed and fixed startup CVAR callback ordering and DPI-scaled
window frame sizing on return from borderless. Failed runs are retained under
`build/borderless-check1` through `check3`; passing checks are under `check4`.
Logs and screenshots are local build artifacts, not source assets.

Manual Alt-Tab/input focus, multiple monitors, monitor hotplug, legacy
DirectDraw fallback and a separate Windows 10 machine were not runtime-tested.
Existing focus-loss mouse-release handling remains in use; no input worker or
protocol change was introduced.

## Review provenance

Plan: `docs/plans/2026-10-04-gitnexus-plan-borderless-fullscreen-display-mode.md`.
The requested three-way selector replaces the initial checkbox proposal.
The plan remains immutable. Re-anchoring after its documentation-only commit
confirmed all cited HEAD blobs unchanged; worktree changes are the planned
Windows/menu implementation and its regression harness. No unrelated edits
were included. Source review and compiler/runtime checks cover virtual dispatch
that GitNexus cannot resolve. A full graph rebuild corrected inconsistent
incremental query results; the graph remains navigational evidence, with
bounded execution-flow coverage, rather than a proof of C++ semantics.
