# GitNexus Engineering Plan

> Task: four-area engine performance investigation. Evidence at 2902016f963e127eff8b5f485cfd870673a900cf; CLI 1.6.12 index current. Deep preference retained. MCP unavailable; source-weighted CLI navigation.
> Provenance schema 2; digest 0a9c85780067d9afcd0764f307b60891e3cee927ee11eaeb5ec7826d10fd82cd

## 1. Objective
Find measurable CPU/frame-rate improvements in all four requested areas while preserving gameplay and interoperability.

## 2. Current Behaviour
[verified] SetState invokes mutable actions in order and handles actor destruction (p_mobj.cpp:505-614). FindInventory walks the live chain and supports subclasses (969-999). Prior null-player and actor fast paths did not demonstrate benefits and were removed (actor-and-server-statistics-investigation.md; profile-guided-optimization.md).

## 3. Relevant Architecture
[verified] Inventory Add/Remove updates a linked chain with ownership callbacks (p_mobj.cpp:780-829). Block iterator deduplicates per query, preserving encounter order (p_maputl.cpp:870-954). RunScript wraps synchronous bytecode execution and named event lookup (p_acs.cpp:9172 onward). Capture copies matrices/parameters and builds pipeline/sampler keys for ordered draws (vk_legacy.cpp:245-298).

## 4. GitNexus Findings
[graph] context SetState finds explosion/movement/spawn consumers but warns seven unresolved receiver calls. RunScript context finds P_StartScript, Tick, StartTypedScripts and StopScriptsFor. Capture context finds Append, matrix helpers and sampler lookup. File impacts are UNKNOWN, not safe; source establishes consumers. FindInventory and Next overloads remain ambiguous until symbol-level edit selection. Named flow query returned definitions, no processes. MCP resources/cluster data unavailable; current CLI index and source provide navigation.

## 5. Statement-Level PDG Findings
Bounded controls queries on actor/ACS/Vulkan files found unrelated functions or constructor controls, not reliable slices of target hot paths. No fabricated PDG constraints. [verified] Action/destruction, ownership callbacks, traversal order and frame fencing are the governing source constraints.

## 6. Proposed Changes
First collect current active NUTS/SF227 profiles, then add bounded opt-in instrumentation or sampling where inclusive phases are insufficient. Actor/action work targets repeated class/state/expression operations; collision targets candidate traversal and per-query storage; ACS/inventory targets repeated lookup/dispatch; Vulkan targets redundant capture/parameter/resource bookkeeping. Specific edits remain conditional on source-confirmed equivalence and measurements. No algorithm or cache is claimed safe before its invalidation/ordering proof.

## 7. Implementation Sequence
1. Save current normal/profile binaries and isolated settings; record fresh profiles.
2. Rank concrete hot operations in the actor, collision and ACS/inventory paths; investigate and test each candidate independently with fresh impact checks.
3. Investigate capture/parameter/resource redundancy, keeping Vulkan draw order.
4. Remove candidates without benefit; run differential state/RNG and exact-pixel/synchronization tests for retained changes.
5. Repeated final A/B gameplay/server measurements, January interoperability, docs, normal/profile rebuild, commit/push master.

## 8. Test Strategy
Use existing gameplay and private-server harnesses. Keep sound enabled/output muted, same copied INI, 1920x1080, no competing build/index. Fixed-tick simulation tests and selected monster/RNG hashes separate behavior from FPS. New extracted-source differential fixtures must cover edge cases of each changed routine, including nested mutation or invalidation if caching is introduced. Vulkan tests cover effects, target/orientation, blending, lifetime and MSAA.

## 9. Risk and Impact Analysis
[verified] These shared paths are heavily used; empty file impact is incomplete evidence. Fresh symbol impacts required immediately before edits, warnings reported. Prefer immutable lookup optimization or query-local work over world caches. Parallel work only if profiling identifies independent snapshots with deterministic ordered consumption.

## 10. Files Expected to Change
Production candidates: p_mobj.cpp, p_maputl.cpp and related declarations, p_acs.cpp and related declarations, Vulkan capture/drawlist. Narrow callees may be selected after profiling and fresh graph/source checks. Diagnostics/tests/docs as needed. Existing network workers and protocol files remain unchanged.

## 11. Reusable Implementation Context
```json
{
  "implementation_context": {
    "task_summary": "Investigate and implement measured improvements in actor actions, collision, ACS/inventory and Vulkan capture",
    "acceptance_criteria": [
      "Investigate all four requested areas against current build",
      "Preserve serial actor/action/RNG/collision order and January protocol",
      "Retain only measured benefits; remove ineffective experiments",
      "Repeated uncapped 1920x1080 gameplay and fixed-tick simulation A/B tests",
      "Build normal/profile Windows x64 and push clean master"
    ],
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "2902016f963e127eff8b5f485cfd870673a900cf",
      "generated_plan_path": "docs/plans/2026-10-04-gitnexus-plan-engine-hot-path-optimization.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "0a9c85780067d9afcd0764f307b60891e3cee927ee11eaeb5ec7826d10fd82cd"
      },
      "cited_path_manifest": [
        {
          "path": "docs/acs-event-dispatch-optimization.md",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:380849b77ce57747be6f995f1d548ee40d636d2e2d4fae3b2991bdce2b141343",
          "index_digest": "sha256:380849b77ce57747be6f995f1d548ee40d636d2e2d4fae3b2991bdce2b141343",
          "worktree_digest": "sha256:b39b26680faa2e1b753862a40de79a0377f353beb38f24863395b97e14c68439",
          "untracked_digest": "absent"
        },
        {
          "path": "docs/actor-and-server-statistics-investigation.md",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:d2e43d58876a8cf6ae9fd5877131d5cf7df076c3aa6cda174973d82963601ee7",
          "index_digest": "sha256:d2e43d58876a8cf6ae9fd5877131d5cf7df076c3aa6cda174973d82963601ee7",
          "worktree_digest": "sha256:5c98e7956ea50a493d86b0bb35e557f441e0b68b6a30e7101ada598530619afa",
          "untracked_digest": "absent"
        },
        {
          "path": "docs/profile-guided-optimization.md",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:c3e11e6c294d551a4104872d6816e62ebdc715fc8d86b52276df1d7038e2f717",
          "index_digest": "sha256:c3e11e6c294d551a4104872d6816e62ebdc715fc8d86b52276df1d7038e2f717",
          "worktree_digest": "sha256:5565e1009daef9ac92e56cfb717d9256d7f20020a5488da2a7ba329ebbb59449",
          "untracked_digest": "absent"
        },
        {
          "path": "docs/serial-actor-optimization.md",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:4cbd0ca815bea8717ffc521de20b6183869481c7b2d47480bcb12dc6742da0bd",
          "index_digest": "sha256:4cbd0ca815bea8717ffc521de20b6183869481c7b2d47480bcb12dc6742da0bd",
          "worktree_digest": "sha256:e9883ece1e1d32050cd28f1f31fba4bb04b11ef34fcae60618abab3a0650478e",
          "untracked_digest": "absent"
        },
        {
          "path": "docs/serial-collision-followup.md",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:dec5d7000a1e8abcc397d11832da7ec9200d70a19f9b054cea3ea6005c641270",
          "index_digest": "sha256:dec5d7000a1e8abcc397d11832da7ec9200d70a19f9b054cea3ea6005c641270",
          "worktree_digest": "sha256:02b78e149b19feaa6b063c829de5650c13e181b792d95f12eb450624f60cc085",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_acs.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:c8b3c12555ce8920f49cb0c7a4b9db0364d2b564109358eea6b600a3a89fee49",
          "index_digest": "sha256:c8b3c12555ce8920f49cb0c7a4b9db0364d2b564109358eea6b600a3a89fee49",
          "worktree_digest": "sha256:a85737e46771228105cb823dfeb7704c89f79db47bb5856505c2c87c9a29621b",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_maputl.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:a2f90041c39a5ab3a1235de40489814e509b17dd9f6b441812846371dda2f018",
          "index_digest": "sha256:a2f90041c39a5ab3a1235de40489814e509b17dd9f6b441812846371dda2f018",
          "worktree_digest": "sha256:2612ed136d94b01c45bb7afa08b18c2edc7dbb894b5de0481e111178f9a1535b",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_mobj.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:43a3678781958a13e5eef76b34c726720bd77f09da3abbd6a3b228ce20024c12",
          "index_digest": "sha256:43a3678781958a13e5eef76b34c726720bd77f09da3abbd6a3b228ce20024c12",
          "worktree_digest": "sha256:017a02b5e4f9b12c900243cc0bff4326b16b4a38da8969d77d29e2bc08a67880",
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
          "head_digest": "sha256:1e6dc394848353200b5dabde8b6aff2c7de3be869d58abf0120ad95c6a4980f0",
          "index_digest": "sha256:1e6dc394848353200b5dabde8b6aff2c7de3be869d58abf0120ad95c6a4980f0",
          "worktree_digest": "sha256:7b2589242f82e6a8cc0522c7e15b7e8c7c5541fdcfcfdcb547aec4aea90c173c",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/analyze-play-profile.py",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:44206e9365376681256cd1c669669c9c049ea78b5ba2c60a48cbbae7ba89e413",
          "index_digest": "sha256:44206e9365376681256cd1c669669c9c049ea78b5ba2c60a48cbbae7ba89e413",
          "worktree_digest": "sha256:7bb7cf797b202783fd3ae219ce8b115fc72403f4d69f6a0ed6d810a26828a10a",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/benchmark-profile-server.py",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:df12ed1fbaace7055048e398f1e9b43a6ca9319767b81e89aef95593fb910000",
          "index_digest": "sha256:df12ed1fbaace7055048e398f1e9b43a6ca9319767b81e89aef95593fb910000",
          "worktree_digest": "sha256:86a920c63f1e2ade5727c76ea11170d95ef6f15aaf527d3517f443d2961fff96",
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
        }
      ]
    },
    "primary_symbols": [
      {
        "symbol": "AActor::SetState",
        "file": "src/p_mobj.cpp",
        "lines": "505-614",
        "role": "Serial state/action entry"
      },
      {
        "symbol": "AActor::FindInventory",
        "file": "src/p_mobj.cpp",
        "lines": "969-999",
        "role": "Repeated inventory query"
      },
      {
        "symbol": "FBlockThingsIterator::Next",
        "file": "src/p_maputl.cpp",
        "lines": "870-954",
        "role": "Spatial candidate traversal"
      },
      {
        "symbol": "DLevelScript::RunScript",
        "file": "src/p_acs.cpp",
        "lines": "9172-9256",
        "role": "ACS execution setup"
      },
      {
        "symbol": "LegacyContext::Capture",
        "file": "src/vulkan/vk_legacy.cpp",
        "lines": "245-298",
        "role": "Per-draw state capture"
      }
    ],
    "related_symbols": [
      {
        "symbol": "DrawList::Append",
        "relationship": "Capture calls Append",
        "relevance": "Parameter copying and batching"
      },
      {
        "symbol": "AActor::AddInventory/RemoveInventory",
        "relationship": "inventory mutation",
        "relevance": "Invalidation boundaries for any lookup optimization"
      }
    ],
    "execution_path": [
      "Serialized thinker -> SetState -> DECORATE action -> collision/inventory/ACS callbacks",
      "ACS running scripts may synchronously dispatch nested scripts and mutate world",
      "Renderer capture -> ordered DrawList -> frame-fenced Vulkan submission"
    ],
    "pdg_constraints": [],
    "architectural_patterns": [
      {
        "pattern": "Owner-thread execution and fence-retired renderer resources",
        "example_location": "src/vulkan/vk_legacy.cpp:245",
        "usage_guidance": "Avoid asynchronous live actor access; preserve immutable draw snapshots"
      }
    ],
    "files_to_modify": [
      {
        "file": "src/p_mobj.cpp",
        "symbols": [
          "AActor::SetState"
        ],
        "intended_change": "Profile targeted work, then implement only safe measured reductions"
      },
      {
        "file": "src/p_maputl.cpp",
        "symbols": [
          "FBlockThingsIterator::Next"
        ],
        "intended_change": "Profile targeted work, then implement only safe measured reductions"
      },
      {
        "file": "src/p_acs.cpp",
        "symbols": [
          "DLevelScript::RunScript"
        ],
        "intended_change": "Profile targeted work, then implement only safe measured reductions"
      },
      {
        "file": "src/vulkan/vk_legacy.cpp",
        "symbols": [
          "LegacyContext::Capture"
        ],
        "intended_change": "Profile targeted work, then implement only safe measured reductions"
      },
      {
        "file": "src/vulkan/vk_drawlist.cpp",
        "symbols": [
          "DrawList::Append"
        ],
        "intended_change": "Profile targeted work, then implement only safe measured reductions"
      }
    ],
    "tests": [
      {
        "file": "tools/benchmark-vulkan-gameplay.py",
        "scenarios": [
          "Same INI, active SF227 and corner NUTS, all eligible monsters activated, baseline/candidate repeated interleaved"
        ]
      },
      {
        "file": "tools/benchmark-profile-server.py",
        "scenarios": [
          "Private server workload with identical WADs, tick hashes/RNG evidence where applicable"
        ]
      },
      {
        "file": "tools/vulkan/scene-check.cpp",
        "scenarios": [
          "Existing exact pixel and resource lifetime coverage; extend for changed behavior"
        ]
      },
      {
        "file": "tools/vulkan/legacy-check.cpp",
        "scenarios": [
          "Blend sentinel, viewport/target, effect and MSAA coverage"
        ]
      }
    ],
    "verification_commands": [
      "powershell -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "powershell -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-profile-detail.ps1",
      "cmd /c C:/Codex/CPP26-Toolchain/vulkan/build-checks.cmd",
      "python tools/benchmark-vulkan-gameplay.py --help",
      "python tools/benchmark-profile-server.py --help"
    ],
    "risks": [
      "Actor callbacks can mutate state and destroy actors during queries",
      "Inventory ownership/GC/savegame paths invalidate naive pointer caches",
      "Collision traversal order affects callbacks and RNG",
      "Vulkan state caches require exact invalidation and resource lifetime",
      "Small FPS changes may be noise"
    ],
    "assumptions": [
      "Check no competing game processes before timings",
      "Verify copied INI at 1920x1080; mute only process output and keep audio execution",
      "Reprofile current executable because previous renderer changes alter workload balance"
    ],
    "open_questions": [
      "Which action/ACS operations dominate exclusive CPU work?",
      "Which of four candidate areas produces repeatable benefit?"
    ],
    "avoid": [
      "Do not modify mods, protocol layout or compatibility string",
      "Do not change actor/action/RNG order or skip eligible effects",
      "Do not reintroduce previous rejected actor fast paths without new evidence",
      "Do not claim overall improvement from microbenchmarks or inclusive timing",
      "Do not add speculative worker access to mutable world state",
      "Do not edit personal INI",
      "Do not keep unsuccessful candidate code/comments"
    ]
  }
}
```

## 12. Assumptions and Open Questions
No guaranteed gain in every category; completion includes an evidence-backed rejected candidate. Additional live-world threading and mod rewrites are deferred. Previous profile durations include nested work and instrumentation overhead. A low NUTS FPS may remain even after meaningful improvements.

## 13. Definition of Done
All four areas investigated; beneficial safe changes implemented, ineffective experiments removed; repeated evidence and limitations published; regression checks pass; current Windows x64 normal/profile artifacts installed, clean master pushed.
