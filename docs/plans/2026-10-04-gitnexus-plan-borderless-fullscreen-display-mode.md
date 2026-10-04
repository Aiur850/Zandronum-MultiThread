# GitNexus Engineering Plan

> Task: Optional borderless fullscreen on Windows, with desktop gamma protection.
> Evidence: HEAD 622d27066f63416931347306dd2c88f17a4d8f4a; schema-4 index and live CLI runner receipts match. MCP stale prose contradicts the current typed receipt; source and typed metadata govern.
> Depth: Deep/full under existing user preference. Evidence provenance schema 2 is embedded below.

## 1. Objective

Implement the user's borderless fullscreen request across software, OpenGL and Vulkan, with convenient Alt-Tab and disabled brightness/contrast/gamma changes.

## 2. Current Behaviour

[verified] `I_SetMode` passes a boolean fullscreen request to backend creation (hardware.cpp:190-221). `fullscreen` callback queues mode recreation (378-390). `V_DoModeSetup` uses the resulting dimensions for UI scaling (v_video.cpp:1325 onward).
[verified] GL/Vulkan share Windows window creation and gamma-ramp writes (win32gliface.cpp:864-1010). Software D3D9 uses `Windowed` to select device presentation and gamma paths (fb_d3d9.cpp:474-548,1115-1148).

## 3. Relevant Architecture

[verified] BaseWinFB is common to D3D9, DirectDraw and GL. The GL adapter is also used by Vulkan. Keep OS-windowed semantics for borderless so existing focus/input handling stays applicable. Each framebuffer needs immutable actual-mode state, distinct from pending CVAR changes.
[verified] M_Init adds Vulkan's menu option after parsing, without changing asset bytes (menu.cpp:904-923). Use the same runtime pattern.

## 4. GitNexus Findings

[graph] Concept query located I_SetMode, Win32GLFrameBuffer, D3DFB and GoFullscreen. Context reported missing receiver-typed GoFullscreen callers; source confirmed construction calls.
[graph] Upstream impact: BaseWinFB HIGH, 18 direct dependents; Win32Video HIGH, 17; IVideo MEDIUM, 9; slider class MEDIUM, 10. The dependents are backend subclasses plus framebuffer, input, movie, menu/parser and startup translation units; all must rebuild. D3D resource creation LOW (constructor); DirectDraw resource creation LOW (constructor, AttemptRestore, Lock and LockSurf).
[graph] I_SetMode, GL constructors/destructor/creation/gamma and M_Init are UNKNOWN. Source confirms virtual framebuffer creation, V_DoModeSetup, OpenGL gamma setters and D_DoomMain startup. No empty graph result is treated as unused or safe. No affected execution process was enumerated; this is incomplete C++ flow coverage.

## 5. Statement-Level PDG Findings

[graph] hardware.cpp controls query records the I_SetMode display-type switch and null-result fatal branch. Output is bounded; named overload queries are ambiguous. Source verification provides the ordering constraints rather than fabricated PDG edges.
[verified] Exclusive framebuffer teardown precedes desktop-size selection when entering borderless. Gamma restoration must depend on the old framebuffer, not the new setting. Resource reset must retain borderless window style. Keep all window and graphics work on the existing owner thread.

## 6. Proposed Changes

- hardware.cpp/h: add archived `vid_borderless` preference, effective/active mode helpers, native monitor geometry and borderless placement. I_SetMode uses windowed backend presentation and native dimensions when fullscreen+borderless is requested. Preserve preceding dimensions for return and honor ForceWindowed.
- Windows IVideo/backend headers: expose the selected monitor and capture a Borderless flag in BaseWinFB; include it in framebuffer reuse decisions.
- win32gliface.cpp: skip exclusive display changes for borderless, apply popup monitor-sized non-topmost style, disable gamma support/writes/restoration for borderless frames. Restore prior exclusive/gamma state normally when leaving other modes.
- fb_d3d9.cpp/fb_ddraw.cpp: maintain windowed device resources with borderless placement; neutralize gamma without overwriting the archived CVAR.
- i_input.cpp: borderless-specific min-size handling and desktop-change recreation as necessary; preserve existing focus release and Alt-Enter path.
- menu.cpp/optionmenuitems.h: add a Windows-only borderless fullscreen option and make the Gamma/vid_brightness/vid_contrast sliders unselectable while active. Explain native-resolution and disabled adjustment behavior in user documentation.

## 7. Implementation Sequence

1. Commit this plan under existing master-only authorization, after graph change gate.
2. Implement one coherent mode/window/gamma/menu change after fresh impacts for every edited symbol. Rebuild shared-header consumers.
3. Inspect compiled behavior and conduct the authorized renderer checks with isolated settings, enabled muted audio and desktop gamma/mode observations. Address failures without weakening checks.
4. Document limits; graph-gate commit; rebuild committed normal/profile artifacts, install and push master.

## 8. Test Strategy

Use existing build wrappers. Under prior testing authorization, add a scoped Windows integration harness if needed: each renderer starts borderless, has popup/no frame, exactly matches selected monitor, uses desktop dimensions and does not alter gamma; changing gamma CVARs leaves desktop unchanged; switching ordinary/exclusive/borderless and Alt-Enter preserves window dimensions; focus away releases mouse; normal exit leaves desktop state unchanged. Use copied INI and mute the child audio session. Never close unrelated games. Existing January/network interoperability scripts remain available; preserve asset contents and runtime string. If UI automation is unavailable, report manual Alt-Tab/menu gaps explicitly. No FPS claim is required.

## 9. Risk and Impact Analysis

HIGH shared framebuffer/header risk was reported before edits. All direct backend/input/movie/menu consumers rebuild; inherited Windowed meaning stays unchanged. GL context destruction already recreates resources on mode switch. Software failure fallback must not silently create exclusive mode while claiming borderless. Bounds selection must occur after releasing exclusive resources. Existing C++ concurrency and gameplay order are unaffected.

## 10. Files Expected to Change

Windows hardware/backend/framebuffer/input files and menu files listed in the pack, plus a user-facing borderless document and a scoped integration harness if required. No asset or protocol files.

## 11. Reusable Implementation Context

```json
{
  "implementation_context": {
    "task_summary": "Optional Windows borderless fullscreen with desktop gamma protection",
    "acceptance_criteria": [
      "Optional Windows borderless fullscreen in menu and archived console setting; exclusive/windowed defaults preserved.",
      "Software/D3D9, OpenGL and Vulkan cover the selected monitor at desktop resolution without exclusive mode changes.",
      "Borderless performs no desktop gamma writes; brightness/contrast/gamma sliders are disabled and saved values preserved.",
      "Alt-Tab releases input; Alt-Enter still toggles fullscreen, honoring borderless preference.",
      "January compatibility and existing worker/actor behavior are unchanged; deliver both x64 binaries and push master."
    ],
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "622d27066f63416931347306dd2c88f17a4d8f4a",
      "generated_plan_path": "docs/plans/2026-10-04-gitnexus-plan-borderless-fullscreen-display-mode.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "75a72703d72355b43215e20173e67e97a03089ae80e2918095816ed4f8b1b103"
      },
      "cited_path_manifest": [
        {
          "path": "src/gl/system/gl_framebuffer.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:bb37bf80b2e9f3f794bbcf0258ca1bf8a2fc3b9933be17bb9d1983757be959aa",
          "index_digest": "sha256:bb37bf80b2e9f3f794bbcf0258ca1bf8a2fc3b9933be17bb9d1983757be959aa",
          "worktree_digest": "sha256:ccd53021f62ac2c4d883d6c7be8350c5d57a5b7a611aba39e1dee3b2a6f40d4e",
          "untracked_digest": "absent"
        },
        {
          "path": "src/menu/menu.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:2c3a4b9e00659da9b3fe856abd5ae5cea3544b83a0d0510b9f6408b7529e368a",
          "index_digest": "sha256:2c3a4b9e00659da9b3fe856abd5ae5cea3544b83a0d0510b9f6408b7529e368a",
          "worktree_digest": "sha256:7f4976e523b978bab4aef1c7ee43cf8c6dd1606a50a53563c23a13c0ff875517",
          "untracked_digest": "absent"
        },
        {
          "path": "src/menu/optionmenuitems.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:4478f0bb8867dd77bf678c302f2993b7b65f1e67ea54b7cd63d12b0fa5d16e6c",
          "index_digest": "sha256:4478f0bb8867dd77bf678c302f2993b7b65f1e67ea54b7cd63d12b0fa5d16e6c",
          "worktree_digest": "sha256:0e5231bcac69233ed968d59773b1ae6d4acdad60e1f19b1dff53e1c282b197e0",
          "untracked_digest": "absent"
        },
        {
          "path": "src/menu/videomenu.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:71630bc09c95fa5636e4b221060a3b0704ad9ff841a384a73648c87bcce33864",
          "index_digest": "sha256:71630bc09c95fa5636e4b221060a3b0704ad9ff841a384a73648c87bcce33864",
          "worktree_digest": "sha256:73a35be302737dfc0c40256bdbcd02683cf53b93836a5036d4dd6675f334702d",
          "untracked_digest": "absent"
        },
        {
          "path": "src/v_video.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:132f55ce5c967f05b46d07370d128d92ee65fd17ed9d72034591ffdeacc26dc7",
          "index_digest": "sha256:132f55ce5c967f05b46d07370d128d92ee65fd17ed9d72034591ffdeacc26dc7",
          "worktree_digest": "sha256:52bfb3c0acb00a30875fbb3fbacaeadd484022ce4ce6f804fefc360c6da6498f",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/fb_d3d9.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:2b9a88b991e8c0075896d20d1432d74c6a77ef0d2994596139f45071bf6ae985",
          "index_digest": "sha256:2b9a88b991e8c0075896d20d1432d74c6a77ef0d2994596139f45071bf6ae985",
          "worktree_digest": "sha256:f17a3d3062689b6e236f73e9b457eb6369cd5635d4f4a8d8ea14356916369bde",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/fb_ddraw.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:2215de7f0eee8c800414ecadeae79f7df8c4eb4a925df85b8ae63ef0dae2d094",
          "index_digest": "sha256:2215de7f0eee8c800414ecadeae79f7df8c4eb4a925df85b8ae63ef0dae2d094",
          "worktree_digest": "sha256:bad972c4c85bd9540408de6c60112fe56f0d060defa197dbaa5c994528bf051c",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/hardware.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:cb3d79caecd7363b541e2ef3185b63b1677eca6efd153266a4a3c2487c1c8bb0",
          "index_digest": "sha256:cb3d79caecd7363b541e2ef3185b63b1677eca6efd153266a4a3c2487c1c8bb0",
          "worktree_digest": "sha256:1358b0256cb8ce8be16d420155e68a865914a64b88f45118675b31bc20982d9f",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/hardware.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:77aa1550c3280a49372a552ee18340f04dcf4f1fed59d5cdfdf5014cdaae4691",
          "index_digest": "sha256:77aa1550c3280a49372a552ee18340f04dcf4f1fed59d5cdfdf5014cdaae4691",
          "worktree_digest": "sha256:218c8a4e59041da673b54cef14262f4f3d24eaaff8f6d526a1d745ef8414c125",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/i_input.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:4dd1737b8ed21eb2777ced1836534e2930faf4a2d4c02b967883fb7ae9f4c29a",
          "index_digest": "sha256:4dd1737b8ed21eb2777ced1836534e2930faf4a2d4c02b967883fb7ae9f4c29a",
          "worktree_digest": "sha256:1d38400cd5f5857f204db93064985eb24f425d73e0e7e8bb9b0b5c6e5d6a9e1d",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/win32gliface.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:bdc4064228fb5e43a7bc50db1f57f741288cb2eb7429c40b65b8e143c1eaeea4",
          "index_digest": "sha256:bdc4064228fb5e43a7bc50db1f57f741288cb2eb7429c40b65b8e143c1eaeea4",
          "worktree_digest": "sha256:9f3e80b623e71692ebecc6450f1649379afb8b3c43ea08172cfc3d4081237b29",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/win32gliface.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:499f0a2908eaa25bba1faa6cf6ffffa2bf45a81d3b22a49c883a90782dd3c574",
          "index_digest": "sha256:499f0a2908eaa25bba1faa6cf6ffffa2bf45a81d3b22a49c883a90782dd3c574",
          "worktree_digest": "sha256:5f7de991a6e90ba648a5d74bfb467ede49aafb6bc33be8e389b2f0a857dc5640",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/win32iface.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:2c6c5ec348e76378ac99cdc250e8224e441816f919678ecfd12ef0cf8cf0c784",
          "index_digest": "sha256:2c6c5ec348e76378ac99cdc250e8224e441816f919678ecfd12ef0cf8cf0c784",
          "worktree_digest": "sha256:5edc41e2da004f3ef12813dec280e0a6b700e0635615ec305e90ddbb1170e0c5",
          "untracked_digest": "absent"
        },
        {
          "path": "src/win32/win32video.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:edea223c45c87a72e2a7220e9ee8d0e5a83f152a9043bf9f1b9541d7f421c8fc",
          "index_digest": "sha256:edea223c45c87a72e2a7220e9ee8d0e5a83f152a9043bf9f1b9541d7f421c8fc",
          "worktree_digest": "sha256:9b5084ed5dcae3d8535160e86399f52bca32fcd72afc3b07d7673bed078d2cfd",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/build-windows-cpp26.ps1",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:4568a0edf0648d6f8cde016c85c5842f7c81494077d64387c0eac566eda68402",
          "index_digest": "sha256:4568a0edf0648d6f8cde016c85c5842f7c81494077d64387c0eac566eda68402",
          "worktree_digest": "sha256:d016bd82b6648ed6b05bf80d4ac901360eb871b18fcf767b7404eb8770d6be5a",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/test-renderer-compatibility.py",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:3f2e4f2bf7e1ec6a071007c03290fbb3fa939551624d754698b6e7ee7f7a9c47",
          "index_digest": "sha256:3f2e4f2bf7e1ec6a071007c03290fbb3fa939551624d754698b6e7ee7f7a9c47",
          "worktree_digest": "sha256:cbf1e575399d3b57738f1b17d68bec390a04f87f9f81671531a933e68445c5c8",
          "untracked_digest": "absent"
        }
      ]
    },
    "primary_symbols": [
      {
        "symbol": "I_SetMode",
        "file": "src/win32/hardware.cpp",
        "lines": "190-221",
        "role": "mode policy"
      },
      {
        "symbol": "BaseWinFB",
        "file": "src/win32/win32iface.h",
        "lines": "120-141",
        "role": "actual framebuffer mode"
      },
      {
        "symbol": "Win32GLFrameBuffer",
        "file": "src/win32/win32gliface.cpp",
        "lines": "864-1010",
        "role": "hardware window and gamma ownership"
      },
      {
        "symbol": "CreateResources",
        "file": "src/win32/fb_d3d9.cpp",
        "lines": "497-548",
        "role": "software presentation"
      },
      {
        "symbol": "M_Init",
        "file": "src/menu/menu.cpp",
        "lines": "904-923",
        "role": "runtime menu insertion"
      }
    ],
    "related_symbols": [
      {
        "symbol": "FOptionMenuSliderCVar",
        "relationship": "menu control",
        "relevance": "disable affected sliders"
      },
      {
        "symbol": "CreateResources",
        "relationship": "DDraw fallback",
        "relevance": "windowed fallback sizing"
      },
      {
        "symbol": "WndProc",
        "relationship": "Win32 callback",
        "relevance": "display change and window size constraints"
      }
    ],
    "execution_path": [
      "CVAR/menu requests mode recreation",
      "I_SetMode chooses exclusive versus borderless and selected monitor",
      "framebuffer captures borderless mode",
      "windowed presentation covers monitor",
      "gamma setters bypass adjustments",
      "mode destruction restores only owned exclusive/gamma state"
    ],
    "pdg_constraints": [
      {
        "description": "I_SetMode switch and null-result fatal branch are recorded; PDG file query is bounded and not comprehensive.",
        "affected_statements": [
          "src/win32/hardware.cpp:193",
          "src/win32/hardware.cpp:215"
        ],
        "implementation_consequence": "Preserve normal fallback/error behavior; source governs virtual dispatch and teardown ordering."
      }
    ],
    "architectural_patterns": [
      {
        "pattern": "Add menu items at runtime after parsing",
        "example_location": "src/menu/menu.cpp:907",
        "usage_guidance": "Preserve protected PK3 bytes like existing Vulkan option insertion."
      }
    ],
    "files_to_modify": [
      {
        "file": "src/win32/hardware.cpp",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/win32/hardware.h",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/win32/win32iface.h",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/win32/win32video.cpp",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/win32/win32gliface.h",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/win32/win32gliface.cpp",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/win32/fb_d3d9.cpp",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/win32/fb_ddraw.cpp",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/win32/i_input.cpp",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/menu/menu.cpp",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      },
      {
        "file": "src/menu/optionmenuitems.h",
        "symbols": [],
        "intended_change": "Borderless window policy, framebuffer state, gamma protection or menu integration as specified below."
      }
    ],
    "tests": [],
    "verification_commands": [
      "powershell -NoProfile -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "powershell -NoProfile -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-profile-detail.ps1"
    ],
    "risks": [
      "HIGH BaseWinFB and Win32Video shared headers; rebuild all consumers.",
      "Mode changes must destroy exclusive resources before querying desktop bounds.",
      "Do not use requested CVAR state to decide old framebuffer gamma restoration."
    ],
    "assumptions": [
      "Windows only; SDL implementation unchanged.",
      "Desktop native resolution is desired for borderless; retain preceding window/exclusive size for return.",
      "Prior session authorization covers renderer integration checks using copied INI and muted enabled audio."
    ],
    "open_questions": [],
    "avoid": [
      "Do not change actor/network protocols, mods, personal INI or protected assets.",
      "Do not add workers or promise performance improvements.",
      "Do not repeat discovery of established paths."
    ]
  }
}
```

## 12. Assumptions and Open Questions

[assumed] Borderless uses native desktop resolution and refresh. Existing fullscreen setting remains the Alt-Enter switch; the new preference chooses its borderless variant. These choices fit the request and do not require another permission round.
[verified] Prior user authorization permits normal Windows exclusive-create plan saving if WSL atomic rename fails. No unrelated optimizations or renderer overhaul is included. Multi-monitor/hotplug coverage depends on available hardware; report gaps.

## 13. Definition of Done

Selectable optional borderless mode for the three Windows renderers; no borderless desktop gamma writes; disabled adjustment sliders; preserved saved values, window fallback and compatibility; successful x64 normal/detail builds; scope/graph review; committed/pushed master; exact usage and any unverified scenarios reported.
