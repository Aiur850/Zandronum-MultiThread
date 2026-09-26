# GitNexus Engineering Plan: parallel actor sight preparation

## 1. Objective
Implement and measure a conservative parallel calculation within actor ticking, preserving sequential gameplay and January compatibility.

## 2. Current Behaviour
[verified] RunThinkers ticks existing then fresh lists, with actions and GC interleaved. AActor::Tick performs movement, inventory callbacks and state actions. Full concurrent ticks would change ordering.

## 3. Relevant Architecture
[verified] SightCheck mixes a coordinate-only block walk with live wall/plane evaluation. Separate the former; preserve the latter and the original fallback.

## 4. GitNexus Findings
[graph] impact(P_CheckSight,p_local.h) reports CRITICAL,32 direct callers,40 upstream across AI,bots,sound and game actions. All retain the original interface. Implementation declaration splits omit edges: RunThinkers and P_SightPathTraverse report UNKNOWN; source confirms p_tick.cpp:411,d_main.cpp:3133 and p_sight.cpp:721 callers.
Graph rebuilt at cd741c5 using GitNexus 1.6.12/Node26.5 schema4 current identity and empty incompleteReasons. MCP tool staleness text retains an older session value while resource/CLI receipt match HEAD. FTS repair failed for Protocol/Macro tables; named graph queries work. No keyword-search completeness claim.

## 5. Statement-Level PDG Findings
[graph] controls(src/p_sight.cpp) identifies flags/sector guards before intercept insertion (259-290). Output is capped (12/171), not a complete dependence proof.
[verified] Source 443-638 establishes ordered block visits, corner side visits,100-step cap,bounds rejection. Source653-728 keeps RNG/height-sector guards before traversal. Prepared paths must not cache those decisions.

## 6. Proposed Changes
Add pure owned coordinate inputs and prepared block sequences; retain existing serial traversal as reference. Snapshot targeted monsters likely to execute actions, dispatch batches through persistent OrderedWorker instances and join before actor mutation. Validate all coordinate/map inputs on consumption; mismatches use original path. Add optional runtime dual evaluation at the SightCheck level (no second RNG draw).

## 7. Implementation Sequence
1. Add pure path helper, batch preparation/replay and disabled-by-default controls in one coherent implementation.
2. Build and test path math and queue concurrency; compare serial/prepared visibility at runtime.
3. Benchmark three modes (original, serial preparation, parallel preparation), document outcomes, commit/push and package. Leave disabled if slower.

## 8. Test Strategy
Unit edge cases and randomized serial/parallel equality; engine runtime verification; January-client all-monster MAP01 paired benchmarks. Include all preparation and barriers in thinker timings. Preserve existing packet worker setting for actor comparisons.

## 9. Risk and Impact Analysis
CRITICAL sight caller surface. No changes to caller signatures, RNG calls or live geometry decisions. Cached entries hold opaque main-thread lookup keys only; worker inputs own scalars. Tick-bound cache and exact validation address actor movement,target replacement and reuse. Shutdown joins workers through queue destructors. Existing queue sanitizer evidence will be supplemented with pure workload tests.

## 10. Files Expected to Change
src/p_sight.cpp,src/dthinker.cpp,new src/actor_sight.h and src/sight_path.h,new tests/sight_path_test.cpp,tools/benchmark-monsters.py,docs/multithreading.md and benchmark results.

## 11. Reusable Implementation Context
```json
{
  "implementation_context": {
    "task_summary": "Parallel actor sight-path preparation with serial live-world evaluation",
    "acceptance_criteria": [
      "Windows x64 build",
      "Original serial behavior available",
      "Prepared results validated against serial sight traversal",
      "All-monster benchmark with January client and honest timings"
    ],
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "cd741c5e4a9716a18cfa82e3f45aca856b279d87",
      "generated_plan_path": "docs/plans/2026-09-26-gitnexus-plan-parallel-actor-sight-preparation.md",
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
          "head_digest": "sha256:d888fca0e45071f0cc933d2c8535560c01dce4257ee7813d4d0879b29bf8c476",
          "index_digest": "sha256:d888fca0e45071f0cc933d2c8535560c01dce4257ee7813d4d0879b29bf8c476",
          "worktree_digest": "sha256:463883c7688b58dcbd1dc41da3964aa8e61d634b209846d0bd16315479223df8",
          "untracked_digest": "absent"
        },
        {
          "path": "src/ordered_worker.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:bddabcabf965ec1c6a59ceab025809d989ccac1af61a40f4d64e770d866238c9",
          "index_digest": "sha256:bddabcabf965ec1c6a59ceab025809d989ccac1af61a40f4d64e770d866238c9",
          "worktree_digest": "sha256:bddabcabf965ec1c6a59ceab025809d989ccac1af61a40f4d64e770d866238c9",
          "untracked_digest": "absent"
        },
        {
          "path": "src/p_sight.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:2aabc0d9340cc5c3f5a6ab8d046322dbbe4c2312e173d3ba10e6fc2bc102b7d3",
          "index_digest": "sha256:2aabc0d9340cc5c3f5a6ab8d046322dbbe4c2312e173d3ba10e6fc2bc102b7d3",
          "worktree_digest": "sha256:8ae52e51899e7498093a4e21b0e67b06c4894b08b7b61939e7d5b5f60c934b17",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/benchmark-monsters.py",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:178a88f80a92d4fa424ff7199ce97db40115667a8dba6fabecb56f02d933c790",
          "index_digest": "sha256:178a88f80a92d4fa424ff7199ce97db40115667a8dba6fabecb56f02d933c790",
          "worktree_digest": "sha256:178a88f80a92d4fa424ff7199ce97db40115667a8dba6fabecb56f02d933c790",
          "untracked_digest": "absent"
        }
      ]
    },
    "primary_symbols": [
      {
        "symbol": "RunThinkers",
        "file": "src/dthinker.cpp",
        "lines": "487-515",
        "role": "batch boundary"
      },
      {
        "symbol": "P_SightPathTraverse",
        "file": "src/p_sight.cpp",
        "lines": "443-638",
        "role": "pure block walk plus live geometry"
      }
    ],
    "related_symbols": [
      {
        "symbol": "P_CheckSight",
        "relationship": "caller",
        "relevance": "RNG and water checks remain serial"
      }
    ],
    "execution_path": [
      "snapshot eligible actor/target XY and map bounds",
      "prepare owned block walks on bounded persistent workers",
      "join before ticking",
      "replay matching walks against current world in original order",
      "discard tick cache"
    ],
    "pdg_constraints": [
      {
        "description": "Line flags gate intercept insertion",
        "affected_statements": [
          "src/p_sight.cpp:259",
          "src/p_sight.cpp:290"
        ],
        "implementation_consequence": "Only cell coordinates can be cached; evaluate line flags and planes live"
      }
    ],
    "architectural_patterns": [
      {
        "pattern": "Owned jobs and owner-only completions",
        "example_location": "src/ordered_worker.h",
        "usage_guidance": "reuse existing tested queue; no engine pointers in jobs"
      }
    ],
    "files_to_modify": [
      {
        "file": "src/p_sight.cpp",
        "symbols": [
          "P_SightPathTraverse"
        ],
        "intended_change": "add prepared path replay and source-checked fallback"
      },
      {
        "file": "src/dthinker.cpp",
        "symbols": [
          "RunThinkers"
        ],
        "intended_change": "begin/end batch inside measured interval"
      },
      {
        "file": "src/actor_sight.h",
        "symbols": [],
        "intended_change": "new batch interface"
      },
      {
        "file": "src/sight_path.h",
        "symbols": [],
        "intended_change": "new pure owned-input path math"
      },
      {
        "file": "tests/sight_path_test.cpp",
        "symbols": [],
        "intended_change": "new deterministic path and concurrency tests"
      },
      {
        "file": "tools/benchmark-monsters.py",
        "symbols": [],
        "intended_change": "add actor modes and preserve network benchmark defaults"
      },
      {
        "file": "docs/multithreading.md",
        "symbols": [],
        "intended_change": "record measured limitations"
      }
    ],
    "tests": [
      {
        "file": "tests/sight_path_test.cpp",
        "scenarios": [
          "horizontal/vertical/diagonal/corner and out-of-bounds paths",
          "parallel results equal serial for randomized inputs",
          "bounded traversal and early stop"
        ]
      },
      {
        "file": "tools/benchmark-monsters.py",
        "scenarios": [
          "original, serial preparation, parallel preparation with all monsters activated",
          "runtime serial sight result verification; no mismatches",
          "repeated paired timings include snapshot and barrier costs"
        ]
      }
    ],
    "verification_commands": [
      "powershell -NoProfile -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "python tools/benchmark-monsters.py --help"
    ],
    "risks": [
      "P_CheckSight header CRITICAL: 32 direct callers,40 upstream. All callers keep same interface and live logic.",
      "Speculative work may cost more than saved work; default off absent measured benefit",
      "No claim full actor ticks run concurrently"
    ],
    "assumptions": [
      "Owned coordinate-only calculation is independent: inspect helper for engine access",
      "Exact endpoint and blockmap bound equality required at consumption"
    ],
    "open_questions": [
      "Measure cache hit rate and actual speedup before deciding default"
    ],
    "avoid": [
      "Do not parallelize actor mutations, RNG, GC, actions or network protocol changes",
      "Do not change user INI",
      "Do not cache visibility answers or mutable world geometry"
    ]
  }
}
```

## 12. Assumptions and Open Questions
[inferred] Pure path preparation may help on long sight traces; speculation,copying and barriers may negate it. Full actor ticking,collision resolution,rendering and arbitrary mod action concurrency are deferred. The previous user authorization to save plans normally applies to this Windows checkout.

## 13. Definition of Done
Build succeeds, comparison finds no visibility mismatch in exercised workload, all monsters activated, measured timings reported without claiming whole-tick concurrency, results committed/pushed and binary packaged. Limitations explicitly documented.
