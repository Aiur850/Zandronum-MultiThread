# Windows server player-list crash

The supplied report `zandronum-crash-20261010-114708-5872-0.txt`
identifies build `2e2761d` and an access violation writing address `0x2`.
The stack passes through Windows common controls and the server dialog;
message values include `0x1019` (`LVM_GETCOLUMNA`) for column 1.
The matching executable/PDB resolves the executable dialog frame to
`DoMain` in `src/win32/i_main.cpp`.

`SERVERCONSOLE_SetupColumns` passed an uninitialized `LVCOLUMN` to
`LVM_GETCOLUMN`. Its mask and text destination could therefore contain
arbitrary values. If `LVCF_TEXT` happened to be set, Windows could attempt
to write through an invalid pointer. This is a concrete source defect
consistent with the report; different stack contents explain why another
computer can fail while the developer's computer works.

The heading update now uses a zero-initialized structure with only
`LVCF_TEXT` selected, and sends `LVM_SETCOLUMN` directly. Reading the old
heading was unnecessary. Wins, Frags, Points, and Kills selection and
precedence are unchanged; width, alignment, and other column properties
are not selected for modification. No protocol, game assets, FMOD DLL,
or personal configuration changes are required.

Microsoft's [LVCOLUMN documentation](https://learn.microsoft.com/en-us/windows/win32/api/commctrl/ns-commctrl-lvcolumna)
and [ListView_GetColumn documentation](https://learn.microsoft.com/en-us/windows/win32/api/commctrl/nf-commctrl-listview_getcolumn)
describe the valid-fields mask and required caller-provided text buffer.

GitNexus impact could not resolve incoming calls to the implementation
(UNKNOWN), so callers were also confirmed in source: level loading and
server flag/dialog handling. This change affects the server GUI heading
update only. The crash report contains private memory data and is not
included in the repository.

Both normal and profiling Windows x64 C++26 builds compile and link with
the correction. The reporter's machine still needs to retry the updated
executable; a successful build alone does not establish that every possible
startup failure on other machines is resolved.
