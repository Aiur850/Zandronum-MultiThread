# GitNexus Engineering Plan

> Task: shared engine query optimizations (Deep/full).
> Evidence verified at 663e646021c55ea868a5915337b4b5742c6bcd77; GitNexus schema 4, CLI 1.6.12, Node 26.5.0, current distribution and dependency runtime, index current with no incomplete reasons.
> Evidence provenance schema 2; global dirty digest 0a9c85780067d9afcd0764f307b60891e3cee927ee11eaeb5ec7826d10fd82cd; exact generated plan excluded.

## 1. Objective
Implement the three requested candidates and retain only behavior-preserving, useful measured gains.

## 2. Current Behaviour
[verified] CallFunction repeatedly constructs FName from ACS strings; FindName hashes and compares strings (src/name.cpp:91). SelectTeleDest scans all thinkers once per tagged sector (src/p_teleport.cpp:251). P_PointInSubsector traverses gameplay BSP every call (src/p_glnodes.cpp:1311).

## 3. Relevant Architecture
[verified] Module strings belong to FBehavior; StaticUnloadModules deletes modules (src/p_acs.cpp:2085). Positive FName indices are stable for process lifetime; noCreate misses can become names later. Tag lists are ascending sector indices (src/p_setup.cpp:3463). P_FreeLevelData owns geometry destruction (src/p_setup.cpp:3735). [inferred] Bounded exact lookup reuse can avoid work without scheduling mutable actor state across threads.

## 4. GitNexus Findings
[graph] SelectTeleDest upstream LOW, EV_Teleport direct; CallFunction LOW profileScript caller. FBehavior CRITICAL with 48 direct dependencies; p_local.h CRITICAL 115 importing files. Every importer is covered by full rebuild; ACS users covered by script fixtures and deterministic workload tests. P_FreeLevelData direct P_SetupLevel/P_Shutdown covered by map transitions/shutdown. P_PointInSubsector UNKNOWN: source verifies inline P_PointInSector dependency missed across prototype/definition, with movement, spawning, ACS, sound and HUD callers. No graph zero is proof of safety. Context, query, impacts, clusters/processes and CallFunction ancestry process were consulted; source is authoritative.

## 5. Statement-Level PDG Findings
[graph] SelectTeleDest controls slice returned 42 edges without truncation: compatibility and tid branch precede tag scan, RNG only when multiple tid targets. [verified] Preserve these conditions. CallFunction resolver ambiguity and broad p_glnodes file slice do not prove local dependence; source verification governs those two candidates.

## 6. Proposed Changes
[verified/inferred] FBehavior: lazy module-owned 64-entry positive-name cache keyed by compiled string identifier; dynamic strings bypass it, misses never cached, no borrowed pointers. CallFunction explicit FName conversions use helper. DoCheckActorTexture remains live because texture alias/manager lifetime is distinct. SelectTeleDest: one ordered thinker scan picks lowest matching sector then first matching actor, early return for first tagged sector; tid branch untouched. P_PointInSubsector: bounded exact-coordinate cache of subsector pointer only, retain live sector reads, clear at level teardown and verify geometry creation lifecycle. No arithmetic changes or worker writes.

## 7. Implementation Sequence
1. Save/read/revalidate plan, commit on master, preserve baseline binaries/config.
2. Fresh impacts; implement each isolated candidate and source differential tests; build and measure independently.
3. Remove candidates that do not show useful gains; compare combined survivors and deterministic hashes.
4. Validate transitions, January interoperability, all renderer operation; build normal/profile, document evidence, graph gate, commit/push master.

## 8. Test Strategy
Extract production routines into minimal C++26 fixtures and compare original decisions, including cache collision, misses, reload, exact BSP boundaries and tagged destination order; compile with sanitizers. Use existing fixed-tick engine and gameplay benchmark scripts, interleaved repeated comparisons, copied user INI at 1920x1080, audio enabled but muted process output. Compare monster/RNG traces. Run January interoperability and network regression checks. Do not claim whole-application speedup from isolated lookup microbenchmarks.

## 9. Risk and Impact Analysis
[graph] Shared headers CRITICAL; warn before edits and rebuild all consumers. [verified] Mutable world results and dynamic-string IDs cannot be cached indefinitely. BSP pointer reuse across maps requires explicit clearing. [inferred] Direct-mapped caches can lose on low reuse; retention depends on measurement, not expectation.

## 10. Files Expected to Change
- src/p_acs.h: FBehavior
- src/p_acs.cpp: DLevelScript::CallFunction, FBehavior::StaticLookupName (new)
- src/p_teleport.cpp: SelectTeleDest
- src/p_glnodes.cpp: P_PointInSubsector, P_ClearPointInSubsectorCache (new)
- src/p_setup.cpp: P_FreeLevelData
- src/p_local.h: P_ClearPointInSubsectorCache declaration (new)
Tests and performance report/evidence are also expected.

## 11. Reusable Implementation Context
```json
{
  "implementation_context": {
    "task_summary": "Implement and measure ACS identifier lookup, teleport search, and gameplay BSP query reductions",
    "acceptance_criteria": [
      "Investigate all three and retain only useful measured wins",
      "Preserve actor, sound, RNG and protocol ordering",
      "Normal/profile C++26 Windows x64 builds and clean pushed master"
    ],
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "663e646021c55ea868a5915337b4b5742c6bcd77",
      "generated_plan_path": "docs/plans/2026-10-04-gitnexus-plan-shared-engine-query-optimization.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "0a9c85780067d9afcd0764f307b60891e3cee927ee11eaeb5ec7826d10fd82cd"
      },
      "cited_path_manifest": [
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
          "head_digest": "sha256:536efe165361a01b4d05e1c40c0c41efec34ea09075569335b30dfcf264fd1c8",
          "index_digest": "sha256:536efe165361a01b4d05e1c40c0c41efec34ea09075569335b30dfcf264fd1c8",
          "worktree_digest": "sha256:2972d6a550b47fa8c1dc910776138e770421cd8b1e834ec25bec67a90e866d31",
          "untracked_digest": "absent"
        },
        {
          "path": "src/name.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:ccb9c163f4c108d42919dd02f794ddd028d274a61c1cf43b4efbb023e52bf2ba",
          "index_digest": "sha256:ccb9c163f4c108d42919dd02f794ddd028d274a61c1cf43b4efbb023e52bf2ba",
          "worktree_digest": "sha256:637b02a1c0110cbc12054f11b78622a5a97c27cd7da12dbde25dfdc18baa80f9",
          "untracked_digest": "absent"
        },
        {
          "path": "src/name.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:842ff413f0bd5ac296c41ecf4733bd8f179ec5969ba6ef3d330f2ac108f8fb40",
          "index_digest": "sha256:842ff413f0bd5ac296c41ecf4733bd8f179ec5969ba6ef3d330f2ac108f8fb40",
          "worktree_digest": "sha256:043efbf689b28930c417553bd362fbec78a8eeba10a4b39a4bdcdcf8c290fbda",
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
          "head_digest": "sha256:31c177d2b9e5bf1f4b81c35fa5fca5cf8410b4f1b8813bc02152aab2161774b4",
          "index_digest": "sha256:31c177d2b9e5bf1f4b81c35fa5fca5cf8410b4f1b8813bc02152aab2161774b4",
          "worktree_digest": "sha256:e2e7029ec21737623795fe59062fe9c342dad6ab341759967bc4c008368106dc",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_acs.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:cf844b18215472e1bded76cbeb99648c8b03cce244876cdf114fd956dcdfab5f",
          "index_digest": "sha256:cf844b18215472e1bded76cbeb99648c8b03cce244876cdf114fd956dcdfab5f",
          "worktree_digest": "sha256:d7cb1cfde2e4065a5ac2ca784712c6b50649c5ef9f536ea859b29d6424e08f1a",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_glnodes.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:4435e83d7f4cda8bd6df3219abd1bc5c826bde405cd0dd1fcf4b015b7719de1d",
          "index_digest": "sha256:4435e83d7f4cda8bd6df3219abd1bc5c826bde405cd0dd1fcf4b015b7719de1d",
          "worktree_digest": "sha256:0230f44f3a9a0b28a37eecf9da47ebab31bcae6e721a4cb9e19eccd2f131990c",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_local.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:0bc8482d0c576a23611e7b0709d043630bbba27b5b3ae62312604212b7b527cf",
          "index_digest": "sha256:0bc8482d0c576a23611e7b0709d043630bbba27b5b3ae62312604212b7b527cf",
          "worktree_digest": "sha256:2da0f8755441271080e52187f192d2d8bea74e45f7c51d66e266dd5755c0bd6f",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_setup.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:6bfda0f8179057b1c8973b7234a51b62b72ac1fa124a933d9cf3820596d151ba",
          "index_digest": "sha256:6bfda0f8179057b1c8973b7234a51b62b72ac1fa124a933d9cf3820596d151ba",
          "worktree_digest": "sha256:da36fac1326db7bd45c7793d9c3b77b7ad73dbbf576acbdac611fa694e5a8420",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_spec.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:7742ce092ba5a3436b06973b703a3c22368c25d39f64f0ae0b0600414002d806",
          "index_digest": "sha256:7742ce092ba5a3436b06973b703a3c22368c25d39f64f0ae0b0600414002d806",
          "worktree_digest": "sha256:60c2ce8166cf2cb13daa300015ad523486b462a05044013b76e60998eb34d914",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_teleport.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:74ca6cf66962fe4743f8dc2bc2e361bbdfa730acb5f2410acf7e5c06c65f6520",
          "index_digest": "sha256:74ca6cf66962fe4743f8dc2bc2e361bbdfa730acb5f2410acf7e5c06c65f6520",
          "worktree_digest": "sha256:cf490e2718d3eec40856e3b75347432f93a82e8ac2a131560561de3e282afe3d",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/benchmark-engine-ticks.py",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:215e7fb80b8b196eb31c1ca1503ee706c3dfe2ebc1ca623283eda88e0f10ff8d",
          "index_digest": "sha256:215e7fb80b8b196eb31c1ca1503ee706c3dfe2ebc1ca623283eda88e0f10ff8d",
          "worktree_digest": "sha256:5c21e56680d9d9ff9e3108cfe5951cf2206679be118cbe12af32ff9d29e13e2c",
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
        "symbol": "FBehavior",
        "file": "src/p_acs.h",
        "role": "Shared serial engine query"
      },
      {
        "symbol": "DLevelScript::CallFunction",
        "file": "src/p_acs.cpp",
        "role": "Shared serial engine query"
      },
      {
        "symbol": "SelectTeleDest",
        "file": "src/p_teleport.cpp",
        "role": "Shared serial engine query"
      },
      {
        "symbol": "P_PointInSubsector",
        "file": "src/p_glnodes.cpp",
        "role": "Shared serial engine query"
      },
      {
        "symbol": "P_FreeLevelData",
        "file": "src/p_setup.cpp",
        "role": "Shared serial engine query"
      }
    ],
    "related_symbols": [
      {
        "symbol": "P_InitTagLists",
        "relationship": "tag chain initialization",
        "relevance": "ascending sector order"
      },
      {
        "symbol": "NameManager::FindName",
        "relationship": "ACS identifier resolution",
        "relevance": "positive indices permanent; misses may become names"
      }
    ],
    "execution_path": [
      "ACS CallFunction resolves string/name then operates on live world",
      "EV_Teleport selects first destination in first tagged sector",
      "P_PointInSector delegates to gameplay BSP; callers read live sector fields"
    ],
    "pdg_constraints": [
      {
        "description": "SelectTeleDest compatibility and tid branches precede sector-tag scan; random choice only within tid path",
        "affected_statements": [
          "src/p_teleport.cpp:251"
        ],
        "implementation_consequence": "Keep tid/RNG paths unchanged and preserve first actor within earliest sector"
      }
    ],
    "architectural_patterns": [
      {
        "pattern": "Owner-thread world access",
        "example_location": "src/dthinker.cpp:672",
        "usage_guidance": "No workers reading live actors; exact immutable lookup reuse only"
      }
    ],
    "files_to_modify": [
      {
        "file": "src/p_acs.h",
        "symbols": [
          "FBehavior"
        ],
        "intended_change": "Bounded lookup cache or fewer ordered scans"
      },
      {
        "file": "src/p_acs.cpp",
        "symbols": [
          "DLevelScript::CallFunction",
          "FBehavior::StaticLookupName (new)"
        ],
        "intended_change": "Bounded lookup cache or fewer ordered scans"
      },
      {
        "file": "src/p_teleport.cpp",
        "symbols": [
          "SelectTeleDest"
        ],
        "intended_change": "Bounded lookup cache or fewer ordered scans"
      },
      {
        "file": "src/p_glnodes.cpp",
        "symbols": [
          "P_PointInSubsector",
          "P_ClearPointInSubsectorCache (new)"
        ],
        "intended_change": "Bounded lookup cache or fewer ordered scans"
      },
      {
        "file": "src/p_setup.cpp",
        "symbols": [
          "P_FreeLevelData"
        ],
        "intended_change": "Bounded lookup cache or fewer ordered scans"
      },
      {
        "file": "src/p_local.h",
        "symbols": [
          "P_ClearPointInSubsectorCache declaration (new)"
        ],
        "intended_change": "Bounded lookup cache or fewer ordered scans"
      }
    ],
    "tests": [
      {
        "file": "tools/test-shared-engine-queries.py",
        "scenarios": [
          "Extracted-source differential tests: cached name misses/dynamic strings/collisions/module reload",
          "Teleport sector and thinker order, no targets, tid/RNG unchanged",
          "BSP exact boundaries, collisions, map invalidation and pointer reuse; sanitizers"
        ]
      },
      {
        "file": "tools/benchmark-engine-ticks.py",
        "scenarios": [
          "Interleaved isolated before/after 350-tick NUTS and SF227 workloads",
          "Deterministic monster and RNG hashes"
        ]
      },
      {
        "file": "tools/benchmark-vulkan-gameplay.py",
        "scenarios": [
          "1920x1080 copied personal INI, enabled audio muted per test process; renderer FPS validation"
        ]
      },
      {
        "file": "tools/test-renderer-compatibility.py",
        "scenarios": [
          "January client/server interoperability all renderers"
        ]
      }
    ],
    "verification_commands": [
      "powershell -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "powershell -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-profile-detail.ps1",
      "python tools/benchmark-engine-ticks.py --help",
      "python tools/benchmark-vulkan-gameplay.py --help"
    ],
    "risks": [
      "FBehavior CRITICAL: 48 direct dependencies (46 importing files plus profileScript and StaticLoadModule); full rebuild, ACS and gameplay tests account for them",
      "p_local.h CRITICAL: 115 direct imports; additive declaration only, all rebuilt",
      "P_PointInSubsector UNKNOWN graph: prototype separates body from callers; source shows P_PointInSector wrapper and movement/spawn/sound/ACS consumers"
    ],
    "assumptions": [
      "Compiled module strings immutable after load: confirm writes/decryption before caching",
      "Gameplay BSP partitions immutable within level: check lifecycle and worker call sites before caching",
      "Sector tag chains ascending: P_InitTagLists descending prepend and no other firsttag/nexttag writers"
    ],
    "open_questions": [
      "How much benefit each candidate produces is unknown until measurement",
      "BSP cache geometry invalidation must cover all replacement paths before retention"
    ],
    "avoid": [
      "Do not repeat full repository discovery",
      "No mod changes or protocol/version changes",
      "No cache of mutable collision/texture results",
      "Do not cache dynamic ACS strings or failed name lookups",
      "No shared world mutation on workers",
      "Do not retain ineffective experiments; document rejection",
      "Do not modify personal INI; use copies",
      "Remain on master per user instruction"
    ]
  }
}
```

## 12. Assumptions and Open Questions
- Compiled module strings immutable after load: confirm writes/decryption before caching
- Gameplay BSP partitions immutable within level: check lifecycle and worker call sites before caching
- Sector tag chains ascending: P_InitTagLists descending prepend and no other firsttag/nexttag writers
- How much benefit each candidate produces is unknown until measurement
- BSP cache geometry invalidation must cover all replacement paths before retention
User already authorized normal Windows exclusive-create fallback for the Linux-only plan writer and staying on master. No additional packet worker in this scope.

## 13. Definition of Done
All three investigated, useful safe gains retained and ineffective code removed. Repeated performance evidence and limits documented; deterministic/compatibility checks pass; normal/profile x64 builds installed and clean master pushed.
