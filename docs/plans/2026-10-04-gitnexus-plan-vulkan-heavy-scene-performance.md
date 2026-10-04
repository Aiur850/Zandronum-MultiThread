# GitNexus Engineering Plan

> Heavy-scene Vulkan performance. Evidence at f89298a3a273ec3887e88814ba795ab35cde4a02; index current (schema 4, CLI 1.6.12). Deep analysis selected earlier. MCP unavailable; CLI fallback.

## 1. Objective
Improve measured heavy-scene performance and report remaining bottlenecks honestly.

## 2. Current Behaviour
[verified] Capture copies effect state and builds a dynamic pipeline key per primitive (vk_legacy.cpp:240-290). Scene Draw allocates/updates descriptors per batch (vk_scene.cpp:208-294). Existing final active FPS is worse than OpenGL on SF227 and unchanged on NUTS (docs/native-vulkan-progress.md).

## 3. Relevant Architecture
[verified] Render thread owns device/queue state. SceneFrame retains GPU resources until Reset after a fence. DrawList preserves ordering and parameter identity. Existing workers stay intact.

## 4. GitNexus Findings
[graph] query/context find Capture, Draw, descriptors, frame lifecycle. Scene header impact LOW, direct dependents vk_scene.cpp, vk_legacy.cpp, scene-check.cpp; all covered. Legacy file impact UNKNOWN; source/dispatch tests confirm consumers, not unused. MCP resources unavailable; CLI current index is the navigation source.

## 5. Statement-Level PDG Findings
The bounded file-level controls query returns constructor control edges rather than a reliable Capture slice; symbol anchor returned empty. No fabricated PDG constraints. [verified] Source establishes frame fence ownership, adjacent ordering, and texture feedback guards.

## 6. Proposed Changes
Add opt-in phase/counter diagnostics, then test narrow optimizations: fixed-size pipeline lookup keys, cached sampler/uniform lookups, frame-local descriptor reuse and redundant command avoidance. GPU timestamps only if needed to distinguish GPU costs from queue waits. Each retained optimization needs repeatable timing and correctness evidence. Worker offload is conditional on measured coarse independent work; no speculative worker introduced.

## 7. Implementation Sequence
1. Save baseline executables/config and add opt-in diagnostics.
2. Run frozen and active heavy-scene profiles without competing work.
3. Implement the strongest measured capture/submission candidate with impact checks.
4. Run exact-pixel/validation and A/B trials; remove non-beneficial candidates.
5. Repeat active fights, MAP01 and multiplayer join regression; document, build normal/profile, commit/push master.

## 8. Test Strategy
Use existing standalone scene/drawlist/legacy tests and add assertions for changed cache/state behavior. Keep sound processing enabled and mute only test processes. Use captured views, frozen fights for renderer isolation and active fights for user-facing results. Compare same source except candidate changes, repeated interleaved measurements. No concurrent indexing/builds.

## 9. Risk and Impact Analysis
[verified] Shared mutable renderer state and GPU lifetimes require owner-thread/fence discipline. [inferred] Allocation/descriptor reduction may help CPU-heavy scenes; no promised speedup. Source, compiler and runtime supersede graph.

## 10. Decisions
Keep actor simulation serialized, retain transparency order, and prefer eliminating redundant work before adding workers. GPU/CPU measurements must be reported separately. Work on master as requested.

## 11. Implementation Context
```json
{
  "implementation_context": {
    "task_summary": "Measure and reduce native Vulkan heavy-scene CPU overhead without changing gameplay or render ordering",
    "acceptance_criteria": [
      "Repeated 1920x1080 matched old/new measurements; distinguish frozen-render and active-gameplay results",
      "Retain only changes with repeatable benefits exceeding variation",
      "Exact-pixel, Vulkan sync validation and NUTS multiplayer join remain valid",
      "Preserve January compatibility, OpenGL default, network workers, user INI; commit/push master and build x64 normal/profile"
    ],
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "f89298a3a273ec3887e88814ba795ab35cde4a02",
      "generated_plan_path": "docs/plans/2026-10-04-gitnexus-plan-vulkan-heavy-scene-performance.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "0a9c85780067d9afcd0764f307b60891e3cee927ee11eaeb5ec7826d10fd82cd"
      },
      "cited_path_manifest": [
        {
          "path": "docs/native-vulkan-progress.md",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:24d6da49c4ffaf82ee97d86c2c059c85d4529edbfd9c2c916e8b56dcf8c47f51",
          "index_digest": "sha256:24d6da49c4ffaf82ee97d86c2c059c85d4529edbfd9c2c916e8b56dcf8c47f51",
          "worktree_digest": "sha256:9328aaaa2692817e16fb857f49574ab8c7b3c363395e8949a33ea05fed2dfbfd",
          "untracked_digest": "absent"
        },
        {
          "path": "src/vulkan/vk_device.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:57fc993763bf355709abfe5eff2b7b1ecfc717900af4628cf31467964d7d35b4",
          "index_digest": "sha256:57fc993763bf355709abfe5eff2b7b1ecfc717900af4628cf31467964d7d35b4",
          "worktree_digest": "sha256:57fc993763bf355709abfe5eff2b7b1ecfc717900af4628cf31467964d7d35b4",
          "untracked_digest": "absent"
        },
        {
          "path": "src/vulkan/vk_device.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:36041ebcccba62e09fd36bc78789fb92f080c33cf4d0fb92f182f1cf103bce4e",
          "index_digest": "sha256:36041ebcccba62e09fd36bc78789fb92f080c33cf4d0fb92f182f1cf103bce4e",
          "worktree_digest": "sha256:36041ebcccba62e09fd36bc78789fb92f080c33cf4d0fb92f182f1cf103bce4e",
          "untracked_digest": "absent"
        },
        {
          "path": "src/vulkan/vk_drawlist.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:462ee2a5d40884464478a4b86b22eeca4c81885e64f3c99aecc7a091133e8983",
          "index_digest": "sha256:462ee2a5d40884464478a4b86b22eeca4c81885e64f3c99aecc7a091133e8983",
          "worktree_digest": "sha256:462ee2a5d40884464478a4b86b22eeca4c81885e64f3c99aecc7a091133e8983",
          "untracked_digest": "absent"
        },
        {
          "path": "src/vulkan/vk_legacy.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:b2cfc4bc305ce06452d765046a3f4d2a0fdb1520ed827dd17ee6943d524daacb",
          "index_digest": "sha256:b2cfc4bc305ce06452d765046a3f4d2a0fdb1520ed827dd17ee6943d524daacb",
          "worktree_digest": "sha256:add47cfac9b827b89a58b57c7d36bbff532af817d36b4f6803a9fe2ebb979c16",
          "untracked_digest": "absent"
        },
        {
          "path": "src/vulkan/vk_scene.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:a7b72804a236d96aff02c8a532c5b879b270ae2a3810c005f2045a7df4ee7d20",
          "index_digest": "sha256:a7b72804a236d96aff02c8a532c5b879b270ae2a3810c005f2045a7df4ee7d20",
          "worktree_digest": "sha256:d066c4e1ac6f77fdcd467900697ebc02f794857cf12e622ce67308d47ca565ec",
          "untracked_digest": "absent"
        },
        {
          "path": "src/vulkan/vk_scene.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:0c4bf8b204d8f58a7cff8cc462a7c191ecbdf603f6c13495d6e267357017c382",
          "index_digest": "sha256:0c4bf8b204d8f58a7cff8cc462a7c191ecbdf603f6c13495d6e267357017c382",
          "worktree_digest": "sha256:f9f158493c473dcb13152c37153752a7079f99e061581d134f4a3189ba872771",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/benchmark-vulkan-gameplay.py",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:7ad0310a89a89b2b4f6a61cb52585aecf44006d0c58298473f0e31dbbc7ee05b",
          "index_digest": "sha256:7ad0310a89a89b2b4f6a61cb52585aecf44006d0c58298473f0e31dbbc7ee05b",
          "worktree_digest": "sha256:7ad0310a89a89b2b4f6a61cb52585aecf44006d0c58298473f0e31dbbc7ee05b",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/vulkan/drawlist-check.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:bde340684e6f0b51b592367fa91caa7a45a7d27a075bd9b9ba11800a7a321d5a",
          "index_digest": "sha256:bde340684e6f0b51b592367fa91caa7a45a7d27a075bd9b9ba11800a7a321d5a",
          "worktree_digest": "sha256:bde340684e6f0b51b592367fa91caa7a45a7d27a075bd9b9ba11800a7a321d5a",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/vulkan/scene-check.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:ce85a186e48d9cf3aff549ca090e4b70f02aea9c78f110ffd72d71f03bc5b8a3",
          "index_digest": "sha256:ce85a186e48d9cf3aff549ca090e4b70f02aea9c78f110ffd72d71f03bc5b8a3",
          "worktree_digest": "sha256:679d7a412973b5ec74fbb7629c34bc6742d4951083535eee2e65657dcd47c493",
          "untracked_digest": "absent"
        }
      ]
    },
    "primary_symbols": [
      {
        "symbol": "LegacyContext::Capture",
        "file": "src/vulkan/vk_legacy.cpp",
        "lines": "240-290",
        "role": "Per-primitive CPU capture and pipeline lookup"
      },
      {
        "symbol": "SceneFrame::Draw",
        "file": "src/vulkan/vk_scene.cpp",
        "lines": "243-294",
        "role": "Uploads, descriptor allocation and command recording"
      },
      {
        "symbol": "SceneFrame::Descriptors",
        "file": "src/vulkan/vk_scene.cpp",
        "lines": "208-241",
        "role": "Repeated descriptor allocation/update"
      }
    ],
    "related_symbols": [
      {
        "symbol": "DrawList::Append",
        "relationship": "called by Capture",
        "relevance": "Immutable parameters and stable batching"
      },
      {
        "symbol": "CommandFrame::Begin/Submit/Wait",
        "relationship": "frame lifecycle",
        "relevance": "Fence ownership before data reuse"
      }
    ],
    "execution_path": [
      "Legacy dispatch -> Capture -> DrawList::Append",
      "Flush -> SceneFrame::Draw -> descriptors/upload -> command recording",
      "Swap -> submit/present -> retired frame reset"
    ],
    "pdg_constraints": [],
    "architectural_patterns": [
      {
        "pattern": "Fence-owned per-frame resources",
        "example_location": "src/vulkan/vk_scene.cpp:44",
        "usage_guidance": "Reset caches only after the associated fence has retired"
      }
    ],
    "files_to_modify": [
      {
        "file": "src/vulkan/vk_legacy.cpp",
        "symbols": [
          "LegacyContext::Capture",
          "Sampler",
          "Flush",
          "Swap"
        ],
        "intended_change": "Opt-in profiling; measured lookup/allocation reduction"
      },
      {
        "file": "src/vulkan/vk_scene.cpp",
        "symbols": [
          "Draw",
          "Descriptors",
          "Reset"
        ],
        "intended_change": "Opt-in counters/timing; frame-local descriptor/state reuse if measured"
      },
      {
        "file": "src/vulkan/vk_scene.h",
        "symbols": [
          "SceneFrame"
        ],
        "intended_change": "Explicit owned profiling/cache fields if needed"
      },
      {
        "file": "src/vulkan/vk_device.h",
        "symbols": [
          "VulkanDevice",
          "CommandFrame"
        ],
        "intended_change": "GPU timestamps/fence profiling if needed to separate waits"
      },
      {
        "file": "src/vulkan/vk_device.cpp",
        "symbols": [
          "CommandFrame"
        ],
        "intended_change": "Opt-in timestamp readback only after retired fence if needed"
      },
      {
        "file": "src/vulkan/vk_drawlist.cpp",
        "symbols": [
          "DrawList::Append"
        ],
        "intended_change": "Only measured parameter/copy changes preserving identities"
      }
    ],
    "tests": [
      {
        "file": "tools/vulkan/scene-check.cpp",
        "scenarios": [
          "Repeated texture bindings reuse descriptors without changing pixels",
          "Different texture/sampler or retired frame invalidates cache",
          "Resource deletion and attachment changes retain correct lifetime"
        ]
      },
      {
        "file": "tools/vulkan/drawlist-check.cpp",
        "scenarios": [
          "Distinct parameter identity and ordered batches remain exact"
        ]
      },
      {
        "file": "tools/benchmark-vulkan-gameplay.py",
        "scenarios": [
          "Frozen SF227 and NUTS diagnostic A/B",
          "Active SF227 and NUTS matched repetitions plus MAP01 regression"
        ]
      }
    ],
    "verification_commands": [
      "powershell -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "cmd /c C:/Codex/CPP26-Toolchain/vulkan/build-checks.cmd",
      "node .gitnexus/run.cjs analyze --index-only --pdg --force"
    ],
    "risks": [
      "Transparent draw order",
      "Resource lifetime and command buffer state invalidation",
      "Timing overhead and live-fight variability",
      "Removing CPU overhead does not guarantee faster GPU or actor simulation"
    ],
    "assumptions": [
      "Current fixtures/mods and test GPUs remain available; check paths/runtime",
      "No concurrent game/build/index during performance measurements; check processes"
    ],
    "open_questions": [
      "Dominant CPU versus GPU/actor costs need new measurements",
      "MCP transport unavailable; CLI usable; PDG file-level result does not isolate Capture reliably"
    ],
    "avoid": [
      "Do not reorder translucent geometry or simulation",
      "Do not multithread mutable actors or Vulkan device access without new ownership design",
      "Do not change mods, user INI, protocol, or OpenGL default",
      "Do not retain unmeasured speculative optimizations",
      "Do not claim full-frame speedup from frontend-only timings"
    ]
  }
}
```

## 12. Assumptions and Open Questions
See pack. Pipeline/descriptor optimizations are hypotheses until measured. A new concurrency architecture is deferred unless evidence justifies it. The earlier rejected per-draw uniform experiment is not reintroduced without new evidence.

## 13. Definition of Done
Publish measured old/new results, retained improvements and remaining limits; pass render and multiplayer regressions; latest x64 normal/profile builds, clean master pushed. If no candidate wins, remove candidate code and report that outcome.
