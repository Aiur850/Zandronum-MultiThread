# GitNexus Engineering Plan

> Task: Optional native Vulkan renderer. Deep architecture/performance plan.
> Evidence at 2b4599f20cac58d624958816bb050fe9c79e4244; schema2 helper snapshot below. MCP transport unavailable; refreshed CLI graph and source verification used.

## 1. Objective

Deliver an optional native Vulkan renderer alongside the existing software and OpenGL choices, targeting reduced CPU submission cost for monster-heavy scenes.

## 2. Current Behaviour

[verified] hardware.cpp:74-174 selects software (0) or OpenGL (1, default). Win32GLVideo::InitHardware creates WGL. OpenGLFrameBuffer owns FGLRenderer and presentation. Swap calls glFinish before SwapBuffers. Menudef exposes only existing choices.

## 3. Relevant Architecture

[verified] FGLRenderer supplies level traversal, sprites, particles, sectors and offscreen camera textures. FRenderState holds blend/alpha/fog/light data. Core GL entry points are direct imports; extension entry points are globals in gl_api.h. FShader::Load composes variant and mod source before compilation. [inferred] Preserve this scene frontend while implementing a native command backend and a narrowly scoped internal dispatch seam.

## 4. GitNexus Findings

[graph] gl_system.h impact is CRITICAL:43 total,41 direct imports. OpenGLFrameBuffer is MEDIUM:11 direct dependents (renderer, portal, scene, sprite, framebuffer, wipe, material, SDL and Win32 creation). gl_api.h is MEDIUM:44 total. I_CreateRenderer and gl_LoadExtensions implementation impacts are UNKNOWN; source confirms D_DoomMain and InitializeState callers. Query returned renderer, offscreen and shader definitions; file-name enrichment has noisy macro labels, so source is authoritative. MCP transport is closed. CLI uses runner identity schema4, current distribution1.6.12; index refreshed with --index-only --pdg at this checkpoint.

## 5. Statement-Level PDG Findings

[graph, verified] File-anchored PDG returned55 control edges. Relevant slice: Update CanUpdate false flushes and exits; true path draws 2D/rate UI and conditionally swaps. Swap gamma bookkeeping is conditional but glFinish/present are unconditional. [inferred] Native Vulkan must replace full-frame GPU stalls with frame-fence ownership while preserving screenshot/wipe/readback ordering. No cross-thread correctness is inferred from graph edges.

## 6. Proposed Changes

Create isolated src/vulkan device/resource/frame/shader modules using dynamically loaded Vulkan1.4. Test instance/device/surface/queue selection and command submission before coupling to game state. Capture existing primitive/state calls in an internal adapter, emitting native vertex/index buffers, shader modules, pipelines, descriptors and vkCmdDraw batches. Retain per-draw parameters in immutable frame storage; merge adjacent compatible draws without reordering. Compile legacy effect sources into SPIR-V with explicit builtin/uniform adaptation and checked diagnostics. Implement render targets, texture lifetime, depth/stencil, clipping, screenshots and presentation. Add vid_renderer2 and menu item only with playable coverage. Keep default1. Dependencies are pinned Khronos headers SDK1.4.363.0 and glslang16.6.0, separately licensed; no machine-specific paths in committed build definitions.

## 7. Implementation Sequence

1. Save and commit plan.
2. Implement/validate standalone native device and frame/resource core; build reproducible dependency configuration.
3. Implement shader/texture/draw batching with deterministic native image checks.
4. Add dispatch and Windows lifecycle after symbol impacts; preserve GL path.
5. Complete world/sprites/HUD/models/lights/portals/wipes/readback parity; expose Vulkan selection.
6. Validate January networking, OpenGL/software regressions and synchronized GPU lifetimes.
7. Run repeated sound-enabled controlled comparisons; record CPU/GPU and draw counts.
8. Build normal/profile executables, commit/push master and package only validated status.

## 8. Test Strategy

See context pack. New backend first runs without game globals. Smoke tests must have assertions/pixel oracles, not only successful launch. Use validation diagnostics to detect synchronization/lifetime errors; verify negative cases. Performance runs require fixed scene/camera, audio enabled and session muted; compare renderer CPU submission separately from simulation and presentation waits. No compiler/index activity during timing.

## 9. Risk and Impact Analysis

Critical shared-header impact requires preserving direct consumers. Framebuffer direct dependents listed in section4 continue using the same interface; SDL does not enable the Windows-only backend. Every resource remains live until submitted work is retired. Queue submission and command-pool access are single-owner initially; workers may be introduced only after immutable draw-list evidence and timing. Newest API revision is not evidence of higher FPS. Existing unvalidated ancestry changes are a separately documented checkpoint.

## 10. Files Expected to Change

See context pack. New native modules, shader adaptation and focused tools precede edits to existing rendering integration. Each existing symbol requires fresh upstream impact before mutation.

## 11. Reusable Implementation Context

```json
{
  "implementation_context": {
    "task_summary": "Optional native Vulkan 1.4 backend with ordered batching, existing hardware scene traversal and unchanged protocols",
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "2b4599f20cac58d624958816bb050fe9c79e4244",
      "generated_plan_path": "docs/plans/2026-10-03-gitnexus-plan-native-vulkan-renderer.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "0a9c85780067d9afcd0764f307b60891e3cee927ee11eaeb5ec7826d10fd82cd"
      },
      "cited_path_manifest": [
        {
          "path": "src/CMakeLists.txt",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:a5600fdb90fd4a4190bc61c28509687da00a852593e0076f374c589b4e2ed73b",
          "index_digest": "sha256:a5600fdb90fd4a4190bc61c28509687da00a852593e0076f374c589b4e2ed73b",
          "worktree_digest": "sha256:c4f5b19484fe79da51de812328b45fdcbb1ec5f5ea9f52ee2d625e41111dbdb0",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/api/gl_api.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:da41a1bb82caad2a1927c28abc5193a8cef338bdf8746946d0a24fac2bccb9e9",
          "index_digest": "sha256:da41a1bb82caad2a1927c28abc5193a8cef338bdf8746946d0a24fac2bccb9e9",
          "worktree_digest": "sha256:f3891adb582e1b38e9603191d6bcc582b1a5b64680a355d88e4faa7aa3babd36",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/renderer/gl_renderer.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:9f40f36334085739d0ecb60a13b2b33c08b4899c0f2dc62d2caef21ddc4ecaa0",
          "index_digest": "sha256:9f40f36334085739d0ecb60a13b2b33c08b4899c0f2dc62d2caef21ddc4ecaa0",
          "worktree_digest": "sha256:ea3956fd2273cadf4802c5fef4c266ffdfc5223fd2cc0f89a0aab958e91fbb09",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/renderer/gl_renderstate.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:f135a239b35839b894399526f59ba917f8e956657d10a138fc977f749481a856",
          "index_digest": "sha256:f135a239b35839b894399526f59ba917f8e956657d10a138fc977f749481a856",
          "worktree_digest": "sha256:024cad8e295d11bca8f9a291a682ad0a902a421e7088de3ae5b3b372cb3b0cf5",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/shaders/gl_shader.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:0d5bc75c0ee5f389e231f3e89b252beac8b01d169031606e1abe7991bf536741",
          "index_digest": "sha256:0d5bc75c0ee5f389e231f3e89b252beac8b01d169031606e1abe7991bf536741",
          "worktree_digest": "sha256:950bb1b905edde5f78a86555b061a46367d17b63f5e78275b4d89a5aeee29347",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/system/gl_framebuffer.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:7aabfd00f2372681f054e301159ed395aecf51213f9efa67dcef79a90df9f5ae",
          "index_digest": "sha256:7aabfd00f2372681f054e301159ed395aecf51213f9efa67dcef79a90df9f5ae",
          "worktree_digest": "sha256:7d7abd9c2f522767f5f14b6d3d5f9b3ac28a2979a7a350c7e349a59383a7bb25",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/system/gl_framebuffer.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:83d5743db32417c4c586bf4636b4d8e8b096d6554ae96f20d16a85a165fdccfb",
          "index_digest": "sha256:83d5743db32417c4c586bf4636b4d8e8b096d6554ae96f20d16a85a165fdccfb",
          "worktree_digest": "sha256:863ef6a2df1611fc27bd90ba7a98e57b706399d5fc82a83171fec8913be1c1e5",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/system/gl_interface.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:39721ad94184a891b01ebb08bf56153d5ea0654b738aedc2b9369b5876130a25",
          "index_digest": "sha256:39721ad94184a891b01ebb08bf56153d5ea0654b738aedc2b9369b5876130a25",
          "worktree_digest": "sha256:5c3beb7bbf1031a04f2c229a6e5a51ea378b628b03ff1f79e4dbdf6f4866ceeb",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/system/gl_interface.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:7538ce85f797eb13e6454a6e50bdde56a79583778ff926459ed634b5aed4994a",
          "index_digest": "sha256:7538ce85f797eb13e6454a6e50bdde56a79583778ff926459ed634b5aed4994a",
          "worktree_digest": "sha256:f0dc75593a7bb12e86e955295e665fd7006a1e85c7252afea3eb3c652bfc7679",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/system/gl_system.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:2456cc9b4a82f611d7f13da78a7870d2cbc067d8c1c0a9d25a32a06b63b65698",
          "index_digest": "sha256:2456cc9b4a82f611d7f13da78a7870d2cbc067d8c1c0a9d25a32a06b63b65698",
          "worktree_digest": "sha256:b42009829ff8bd96984c4d1e1ed890a98da6f85c57dbf3da0c68c60fcc0f4230",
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
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:efcc4b280335d5a2abda3d5d841a626d8544e71d2b6d0b405a8149677d923b72",
          "index_digest": "sha256:efcc4b280335d5a2abda3d5d841a626d8544e71d2b6d0b405a8149677d923b72",
          "worktree_digest": "sha256:b23a21a12330428e69d5b44983658d0dc469233149eeb873a661a69e31a9f403",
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
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:1dcaac5fef2f4fe580b42d213b84c968916a1caa03e24eb49f00b89fd0206efe",
          "index_digest": "sha256:1dcaac5fef2f4fe580b42d213b84c968916a1caa03e24eb49f00b89fd0206efe",
          "worktree_digest": "sha256:4955df45bfe93db36f17247dc7202889c001b94ee3d048e623b847075f64d1be",
          "untracked_digest": "absent"
        },
        {
          "path": "wadsrc/static/menudef.txt",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:ed151c10455f1bb574e68324fa7426c6508571c05b57b2baf48a73d953b4e20c",
          "index_digest": "sha256:ed151c10455f1bb574e68324fa7426c6508571c05b57b2baf48a73d953b4e20c",
          "worktree_digest": "sha256:e545e90a8c22088103b5dbaf715a322e49f73479f6fc8d8a03e0821bb4cad487",
          "untracked_digest": "absent"
        }
      ]
    },
    "acceptance_criteria": [
      "Working native Vulkan world, sprites, HUD, effects and presentation; no OpenGL device in Vulkan mode",
      "Software and OpenGL preserved, OpenGL remains default",
      "January Zan 3.3 protocol and compatibility string preserved",
      "Sound-enabled controlled 1080p comparisons; no claimed speedup without repeated measurements",
      "Failure on unavailable device reports reason, does not silently label another backend Vulkan"
    ],
    "primary_symbols": [
      {
        "symbol": "I_CreateRenderer",
        "file": "src/win32/hardware.cpp",
        "role": "Select hardware frontend"
      },
      {
        "symbol": "Win32GLVideo::InitHardware",
        "file": "src/win32/win32gliface.cpp",
        "role": "Platform context creation"
      },
      {
        "symbol": "gl_LoadExtensions",
        "file": "src/gl/system/gl_interface.cpp",
        "role": "Select rendering dispatch and capabilities"
      },
      {
        "symbol": "OpenGLFrameBuffer::Swap",
        "file": "src/gl/system/gl_framebuffer.cpp",
        "role": "Presentation boundary"
      },
      {
        "symbol": "FShader::Load",
        "file": "src/gl/shaders/gl_shader.cpp",
        "role": "Preserve source variants and mod shaders"
      }
    ],
    "related_symbols": [
      {
        "symbol": "FRenderState",
        "relationship": "source-derived integration",
        "relevance": "Blend, fog, alpha and lights"
      },
      {
        "symbol": "OpenGLFrameBuffer",
        "relationship": "source-derived integration",
        "relevance": "2D, screenshots, wipes and gamma"
      },
      {
        "symbol": "FGLRenderer",
        "relationship": "source-derived integration",
        "relevance": "Shared scene traversal and camera textures"
      },
      {
        "symbol": "Win32GLFrameBuffer",
        "relationship": "source-derived integration",
        "relevance": "Window, fullscreen and resize lifecycle"
      }
    ],
    "execution_path": [
      "Window creation -> Vulkan instance/surface/device -> swapchain and frame resources",
      "Shared scene traversal -> captured vertices, matrices, uniforms, textures and state -> ordered batches -> native Vulkan pipelines and commands",
      "Frame fence permits resource reuse -> acquire -> submit -> present; no GPU-wide idle in ordinary frame path",
      "Resize/shutdown -> drain relevant work -> destroy dependent resources before device/instance"
    ],
    "pdg_constraints": [
      {
        "description": "CanUpdate false flushes then returns; Update condition controls Swap; Swap currently waits via glFinish",
        "affected_statements": [
          "src/gl/system/gl_framebuffer.cpp:192",
          "src/gl/system/gl_framebuffer.cpp:210",
          "src/gl/system/gl_framebuffer.cpp:230"
        ],
        "implementation_consequence": "Preserve update and wipe ordering; Vulkan presentation uses frame fences rather than copying unconditional glFinish"
      }
    ],
    "architectural_patterns": [
      {
        "pattern": "Shared scene frontend and native command backend",
        "example_location": "src/gl/renderer/gl_renderer.cpp",
        "usage_guidance": "Preserve visibility, sort order and effect source; backend owns GPU state, memory and synchronization"
      }
    ],
    "files_to_modify": [
      {
        "file": "src/win32/hardware.cpp",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/win32/win32gliface.cpp",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/system/gl_system.h",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/system/gl_interface.h",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/system/gl_interface.cpp",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/system/gl_framebuffer.h",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/system/gl_framebuffer.cpp",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/renderer/gl_renderer.cpp",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/renderer/gl_renderstate.h",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/api/gl_api.h",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/gl/shaders/gl_shader.cpp",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/CMakeLists.txt",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "wadsrc/static/menudef.txt",
        "symbols": [],
        "intended_change": "Native backend integration; obtain fresh symbol impacts before edits"
      },
      {
        "file": "src/vulkan/",
        "symbols": [],
        "intended_change": "New device, resource, shader and draw backend"
      },
      {
        "file": "tools/vulkan/",
        "symbols": [],
        "intended_change": "Focused device/draw and synchronization smoke tests"
      }
    ],
    "tests": [
      {
        "file": "tools/vulkan/",
        "scenarios": [
          "No loader, insufficient API, unsupported features and present queue",
          "Vulkan validation layers and synchronization validation",
          "Deterministic pixel checks for geometry, alpha/depth/stencil, textures, viewport and offscreen readback",
          "Resize, minimized surface, out-of-date/suboptimal acquire, shutdown and repeated initialization"
        ]
      },
      {
        "file": "tools/test-renderer-compatibility.py",
        "scenarios": [
          "January client/server handshake with Vulkan client added"
        ]
      },
      {
        "file": "tools/benchmark-sound-channels.py",
        "scenarios": [
          "1920x1080 copied INI, same view and activated monsters, session audio muted, no manual input or concurrent builds"
        ]
      }
    ],
    "verification_commands": [
      "powershell -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "node .gitnexus/run.cjs analyze --index-only --pdg",
      "node .gitnexus/run.cjs detect-changes --scope all --repo ."
    ],
    "risks": [
      "Shared gl_system.h CRITICAL:43 dependents,41 direct",
      "Legacy fixed-function and shader behavior must remain visible; unsupported commands cannot silently no-op",
      "GPU lifetimes and upload/draw/readback barriers; queue and pool ownership",
      "Submission speedup may be hidden by actor simulation or fill-rate bottlenecks"
    ],
    "assumptions": [
      "Vulkan 1.4 available on test GPUs: probe reported RTX4090 1.4.325 and AMD integrated 1.4.315; validate required features independently",
      "C++26 normal build and original renderer remain reference baseline"
    ],
    "open_questions": [
      "Complete native render parity and measured benefit remain unproven",
      "Exact batching gains and buffer/descriptor strategy require representative sprite trace measurements",
      "MCP context/clusters/processes unavailable due transport closed; CLI query/impact and source used instead"
    ],
    "avoid": [
      "Do not substitute Zink or OpenGL presentation for native Vulkan",
      "Do not show Vulkan as a selectable working renderer before a playable implementation exists",
      "Do not reorder translucent geometry or alter simulation/packets",
      "Do not disable audio for performance fixtures",
      "Do not mix unvalidated engine candidate gains into Vulkan performance claims"
    ]
  }
}
```

## 12. Assumptions and Open Questions

See pack. Full renderer parity is broad and cannot be inferred from a clear/triangle smoke test. Foundation commits are incomplete until scene integration and acceptance checks pass. Latest public API is Vulkan1.4; header patch version may exceed driver patch version without requiring the latter. Unsupported hardware keeps existing choices available.

## 13. Definition of Done

Native Vulkan renders actual gameplay and UI without OpenGL, preserves supported effects and renderer switching, passes GPU validation and protocol/regression checks, produces x64 normal/profile binaries, documents measured performance and limitations, and is committed/pushed. A plan, device probe or standalone clear is not completion.

