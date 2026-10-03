# GitNexus Engineering Plan

> Task: remaining engine hot paths, followed by a separately planned optional Vulkan renderer.
> Evidence verified at commit 8aa19551986fdce2f5003f887f677cd9a460d2c9; typed index current, schema-4 runner current, no incomplete reasons. MCP per-call staleness prose incorrectly reports eleven commits behind; typed resource and CLI agree on HEAD.
> Evidence provenance schema 2; complete helper snapshot below.

## 1. Objective
Measure and remove redundant engine work while preserving game behavior, then implement Vulkan as an additional selectable renderer. This executable plan covers the initial engine candidates; the renderer receives its own source-verified plan after its seams are established.

## 2. Current Behaviour
[verified] Actor searches traverse normal/fresh thinker lists and repeat parent-chain checks (dthinker.cpp:670). ACS startup/completion builds a temporary script name before DPrintf checks developer (p_acs.cpp:9314,13199; c_console.cpp:1192).

## 3. Relevant Architecture
[verified] Iterators are stack-owned, with a fixed requested class. ParentClass assignments occur in class registration, derived creation and placeholders (dobjtype.cpp:190,299,391). Sound indices already removed the earlier dominant scans. OpenGL renderer directly owns framebuffer and stateful GL drawing (gl_renderer.h; gl_framebuffer.h).

## 4. GitNexus Findings
[graph] context/impact Next resolved no callers: UNKNOWN, confirmed template forwarding plus particle, teleport and ACS runtime stacks. FThinkerIterator class impact CRITICAL: 312 dependencies; direct consumers TThinkerIterator, actor.h, dsectoreffect.h, dthinker.cpp, a_lightning.h, p_acs.h, r_defs.h. All retain existing iterator interface/layout consumers rebuild.
[graph] ScriptPresentation impact CRITICAL: eight direct callers including startup, execution, deferred scripts and diagnostics. Only startup/completion call sites change; helper and error/diagnostic behavior remain intact. Constructor/RunScript impact UNKNOWN; source calls found in P_GetScriptGoing, script controller, typed event execution and P_StartScript.

## 5. Statement-Level PDG Findings
[graph] DPrintf controls returns three edges: developer true gates VPrintf/return count; false returns zero. UID anchoring Next produced no edges; broad file query is truncated and provides no usable local proof. [verified] Source requires advance to NextThinker before returning, existing fresh/stat transitions and null-parent return. Preserve those exactly.

## 6. Proposed Changes
[inferred] Try one-entry per-iterator class-result memoization in FThinkerIterator; reset on Reinit, initialize both constructors, preserve requested-parent comparison. Measure before retaining. Guard the two hot debug-only ScriptPresentation calls with developer. No new shared-state or thread ownership.

## 7. Implementation Sequence
1. Save plan and fresh SF227 baseline with current sound fix.
2. Implement the bounded iterator and ACS candidates after impact checks.
3. Compile C++26, compare query result/order to original, measure isolated and full workload; remove any non-beneficial candidate.
4. Commit/push measured engine work on master per standing user instruction.
5. Plan and implement optional Vulkan with real scene rendering, resources/shaders, presentation, selection and failure handling; keep default unchanged. This is outstanding work, not complete when this initial plan lands.

## 8. Test Strategy
Use actual old/current function bodies for iterator equivalence, repeated/mixed/deep hierarchy cases and normal/fresh/stat iteration. Confirm developer false avoids formatting, true retains exact output. Repeat full-mod SF227 timing with copied INI; final client/server compatibility checks and normal/profile builds. Graphics checks must cover sprites, transparency, portals, dynamic lights, HUD, resize and fallback before Vulkan delivery.

## 9. Risk and Impact Analysis
[verified] Actor order and RNG are gameplay-critical; leave traversal unchanged. [inferred] Cache may lose on interleaved classes, so benchmark. Global hierarchy caches require broader lifecycle invalidation and are not part of this initial experiment. Seven direct iterator dependents compile against new layout; no serialization fields change. No reliable Vulkan gain estimate exists yet.

## 10. Files Expected to Change
src/dthinker.h, src/dthinker.cpp, src/p_acs.cpp; bounded oracle/benchmark tools and measured results documentation. Renderer files will be enumerated in the renderer plan.

## 11. Reusable Implementation Context
```json
{
  "implementation_context": {
    "task_summary": "Measure and optimize remaining serialized engine hot paths before optional Vulkan architecture work",
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "8aa19551986fdce2f5003f887f677cd9a460d2c9",
      "generated_plan_path": "docs/plans/2026-10-03-gitnexus-plan-engine-hotpath-followup.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "0a9c85780067d9afcd0764f307b60891e3cee927ee11eaeb5ec7826d10fd82cd"
      },
      "cited_path_manifest": [
        {
          "path": "docs/sound-channel-index.md",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:1e97f7f01a4cf33feb21d8a88be73394806d80c3f355afc79b9a3e16cf0b9a56",
          "index_digest": "sha256:1e97f7f01a4cf33feb21d8a88be73394806d80c3f355afc79b9a3e16cf0b9a56",
          "worktree_digest": "sha256:1e97f7f01a4cf33feb21d8a88be73394806d80c3f355afc79b9a3e16cf0b9a56",
          "untracked_digest": "absent"
        },
        {
          "path": "src/c_console.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:e6c2d85d726112e7469feb132a09a6aa7fc0ac0e1ebdb3a74846fef63096374f",
          "index_digest": "sha256:e6c2d85d726112e7469feb132a09a6aa7fc0ac0e1ebdb3a74846fef63096374f",
          "worktree_digest": "sha256:099baba24f7924d45bcf913e36bba7ae4be31af3ed393a1c6d06a3f95b95654c",
          "untracked_digest": "absent"
        },
        {
          "path": "src/dobjtype.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:8ca71c0d691354553c75eeabb3f29c98125959e7643fba046656e0c1e9f3c5cf",
          "index_digest": "sha256:8ca71c0d691354553c75eeabb3f29c98125959e7643fba046656e0c1e9f3c5cf",
          "worktree_digest": "sha256:82311fdb8efd7f6d149f2c949648274d06c1f94706ecc601c537dfda1b426ae4",
          "untracked_digest": "absent"
        },
        {
          "path": "src/dobjtype.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:c529f7c4a25feebdbd3826326841eb6746664a98ce3c3c29256e7fa0d1eb6c93",
          "index_digest": "sha256:c529f7c4a25feebdbd3826326841eb6746664a98ce3c3c29256e7fa0d1eb6c93",
          "worktree_digest": "sha256:9baf847ebbcd65e2ba94ba3e244bfb9c7b24a1d424f1f33f7981a5198f8f1f79",
          "untracked_digest": "absent"
        },
        {
          "path": "src/dthinker.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:c712823613edda48f9e892d9e53bec7ba0dbaf6d6a28190cea22f4d77a14e72c",
          "index_digest": "sha256:c712823613edda48f9e892d9e53bec7ba0dbaf6d6a28190cea22f4d77a14e72c",
          "worktree_digest": "sha256:2799f2016e6eefad8c2e8b1caff8a2b31cad664adbfe7afc2db9658e0bf7cf47",
          "untracked_digest": "absent"
        },
        {
          "path": "src/dthinker.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:f70a43b85379ba900e769c0ade5ccc425c653c769fa5a5c7583d047bceb9db40",
          "index_digest": "sha256:f70a43b85379ba900e769c0ade5ccc425c653c769fa5a5c7583d047bceb9db40",
          "worktree_digest": "sha256:186632d0120c8f3d3ccfb567b34d843e0524ad6eac510f88f6518f448336b922",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/renderer/gl_renderer.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:41ec951f492c50c81d30afcb0258d48c5228e34fb4fd47c34e48845c6fc4d5c8",
          "index_digest": "sha256:41ec951f492c50c81d30afcb0258d48c5228e34fb4fd47c34e48845c6fc4d5c8",
          "worktree_digest": "sha256:a358e041e45f708f9c06da00397e44a267f755fb39bd606df2e2f16ecab1e9ef",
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
          "head_digest": "sha256:f2917caa59a47c4350fbd45fc48b00a8304caa0630ab3fb68094a6997093adb2",
          "index_digest": "sha256:f2917caa59a47c4350fbd45fc48b00a8304caa0630ab3fb68094a6997093adb2",
          "worktree_digest": "sha256:549db5d6535b05afe586034beb96af14e54a134c2d0701985a928e2a7600dcd2",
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
          "path": "tools/benchmark-sound-channels.py",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:d18ce8de6e323c7a5db94e7b0293b26675f01e77577c2ffa18eaebe13c1b64b2",
          "index_digest": "sha256:d18ce8de6e323c7a5db94e7b0293b26675f01e77577c2ffa18eaebe13c1b64b2",
          "worktree_digest": "sha256:d18ce8de6e323c7a5db94e7b0293b26675f01e77577c2ffa18eaebe13c1b64b2",
          "untracked_digest": "absent"
        }
      ]
    },
    "acceptance_criteria": [
      "Keep only measured wins",
      "Preserve actor iteration, RNG, script output and January network protocol",
      "Retain normal and profiling x64 builds"
    ],
    "primary_symbols": [
      {
        "symbol": "FThinkerIterator::Next",
        "file": "src/dthinker.cpp",
        "lines": "670-709",
        "role": "Repeated class ancestry checks"
      },
      {
        "symbol": "DLevelScript::RunScript",
        "file": "src/p_acs.cpp",
        "lines": "9172-13127",
        "role": "Suppress unused debug argument formatting"
      },
      {
        "symbol": "DLevelScript::DLevelScript",
        "file": "src/p_acs.cpp",
        "lines": "13133-13200",
        "role": "Script startup debug formatting"
      }
    ],
    "related_symbols": [
      {
        "symbol": "DPrintf",
        "relationship": "CALLS",
        "relevance": "developer guards output"
      },
      {
        "symbol": "PClass::IsAncestorOf",
        "relationship": "CALLS",
        "relevance": "Parent-chain oracle"
      }
    ],
    "execution_path": [
      "Tick or particle/teleport/ACS query -> thinker iterator -> ancestry check",
      "ACS event -> constructor -> script execution -> debug output"
    ],
    "pdg_constraints": [
      "DPrintf output is guarded by developer; argument evaluation currently precedes that guard",
      "Iterator Next must preserve normal/fresh/stat list order and advance-before-return behavior"
    ],
    "architectural_patterns": [
      {
        "pattern": "Stack-owned iterator",
        "example_location": "src/dthinker.h:104",
        "usage_guidance": "Cache is local to the iterator, never global actor state"
      }
    ],
    "files_to_modify": [
      {
        "file": "src/dthinker.h",
        "symbols": [
          "FThinkerIterator"
        ],
        "intended_change": "Optional bounded local type-result cache experiment"
      },
      {
        "file": "src/dthinker.cpp",
        "symbols": [
          "FThinkerIterator constructors",
          "Reinit",
          "Next"
        ],
        "intended_change": "Use cached last class result without changing traversal"
      },
      {
        "file": "src/p_acs.cpp",
        "symbols": [
          "DLevelScript::DLevelScript",
          "DLevelScript::RunScript"
        ],
        "intended_change": "Guard debug-only ScriptPresentation with developer"
      }
    ],
    "tests": [
      {
        "file": "tools/test-thinker-query.cpp",
        "scenarios": [
          "Compare cached/reference results and order for repeated/mixed/deep classes, empty/fresh lists, null parent, restart",
          "Benchmark repeated and mixed types; discard losing candidate"
        ]
      },
      {
        "file": "tools/benchmark-sound-channels.py",
        "scenarios": [
          "Fresh 1920x1080 full-mod SF227 A/B runs",
          "Developer output enabled/disabled equivalence"
        ]
      }
    ],
    "verification_commands": [
      "powershell -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "python tools/benchmark-sound-channels.py --exe build/cpp26/zandronum.exe --commands build/sf227-20261003-132936/commands.json --ini build/cpp26/zandronum-Aiur850.ini --tics 2100 --label engine-next"
    ],
    "risks": [
      "Iterator class CRITICAL: 312 graph dependencies, seven direct consumers",
      "Function caller resolution UNKNOWN; source verification required",
      "Mixed classes may make cache overhead outweigh benefit"
    ],
    "assumptions": [
      "ParentClass writes occur during class construction/loading, not while gameplay iterators are active; confirmed writes in dobjtype.cpp"
    ],
    "open_questions": [
      "Whether renderer needs a native abstraction port or reusable compatible backend; resolve in a separate renderer plan after engine measurements"
    ],
    "avoid": [
      "No mod changes",
      "No actor reordering, parallel actions, RNG changes, sound throttling, or protocol changes",
      "No Vulkan menu entry without working rendering backend",
      "No claim that an OpenGL-to-Vulkan translation layer is a native renderer"
    ]
  }
}
```

## 12. Assumptions and Open Questions
See pack. Vulkan full feature parity and backend architecture remain unresolved; no unsupported rendering modes may be silently ignored. Runtime SF227 timing varies with audio completion; microbenchmarks and repeated A/B provide complementary evidence.

## 13. Definition of Done
Retained changes show repeatable benefit, equivalent behavior checks pass, x64 normal/profile artifacts built and committed source pushed. The full user request remains open until optional Vulkan renders the game correctly with selection and default preservation.
