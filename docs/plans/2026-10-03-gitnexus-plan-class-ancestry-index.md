# GitNexus Engineering Plan

> Evidence at f8c124d03efdb7d4bb9e276c45e3824eecb4fdf9; schema-2 helper provenance below.

## 1. Objective

Replace repeated inheritance walks with bounded read-only queries after class loading, preserving the parent-walk fallback.

## 2. Current Behaviour

[verified] IsAncestorOf walks ParentClass for every query. It is used by IsKindOf and IsDescendantOf. Current full-mod samples show iterator ancestry work in particle and teleport queries. The per-iterator last-class experiment regressed mixed-type queries and was removed.

## 3. Relevant Architecture

[verified] ParentClass writes are RegisterClass, CreateDerivedClass and FindClassTentative. StaticFreeData precedes class deletion; ClearRuntimeData tears down then registers native classes again. d_main.cpp:3057-3059 calls StaticSetActorNums after Dehacked replacements. Native static aggregate initializers must still compile.

## 4. GitNexus Findings

[graph] context(IsAncestorOf) and impact report CRITICAL: 102 dependents, nine flows and thirteen unresolved receiver call sites. Direct consumers IsKindOf, IsDescendantOf and ResolveGotoLabel retain identical query semantics. Constructor/lifecycle resolution is incomplete; source-derived callers include native registration, old/new DECORATE, Dehacked and shutdown. MCP transport failed during incremental index repair; use current CLI graph before edits.

## 5. Statement-Level Findings

[verified/source-derived] Null input falls out of the loop false; self matches true; parent walk order has no side effects. Only mutation and deletion sites invalidate the index; gameplay queries perform no writes. PDG query unavailable after MCP disconnect; no statement-edge claims are made.

## 6. Proposed Changes

[inferred] Add two transient unsigned interval fields per class plus a global ready flag. Build forest preorder subtree ranges iteratively, reject malformed input and leave the old path active on failure. Fast path requires completed index and both classes indexed. Invalidate before every hierarchy assignment and before deletion. Build once after all patches through StaticSetActorNums. Add a compile-only diagnostic oracle comparing every indexed answer to the original walk.

## 7. Implementation Sequence

1. Save this plan and refresh/verify graph.
2. Implement independent interval builder and oracle tests.
3. Integrate lifecycle and fallback after impacts; rebuild C++26.
4. Compare runtime answers and state/RNG, measure clean warm SF227 A/B, remove changes without benefit.
5. Commit/push retained changes, then continue the separate native Vulkan renderer work.

## 8. Test Strategy

See pack. Tests cover disconnected forests, deep trees without recursion, cycles and invalid parents, invalidation/rebuild, query self/null/non-descendant cases. Compare actual production predicate to old walk. Keep full-mod no-input timing separate from validation builds and build/index processes. Muting occurs in the Windows audio session, preserving game audio state.

## 9. Risk and Impact

CRITICAL shared query affects actor actions, inventory, DECORATE, ACS, rendering and network validation. All callers receive unchanged booleans. No actor traversal, serialized identity, RNG or packet changes. Read-only data in gameplay; startup/reload concurrency must be source-verified against worker ownership. Index failure safely selects original walk.

## 10. Files Expected to Change

src/dobjtype.h, src/dobjtype.cpp, src/info.cpp, new src/class_ancestry.h and focused test/results tools.

## 11. Reusable Implementation Context

```json
{
  "implementation_context": {
    "task_summary": "Read-only ancestry intervals for repeated actor type queries",
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "f8c124d03efdb7d4bb9e276c45e3824eecb4fdf9",
      "generated_plan_path": "docs/plans/2026-10-03-gitnexus-plan-class-ancestry-index.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "0b3d4487299ce06635a289d7ad51f3eeaef9ff0308e18e7257aaf687d668212f"
      },
      "cited_path_manifest": [
        {
          "path": "src/d_main.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:49534eadab68fcb07f52beaa4a0fb1f8fc05e436e02b87bb5329b6a4a3198550",
          "index_digest": "sha256:49534eadab68fcb07f52beaa4a0fb1f8fc05e436e02b87bb5329b6a4a3198550",
          "worktree_digest": "sha256:8de79fd2aa4e42d6f95d470a53270281131483976f882ea02060cf937ce5b9e5",
          "untracked_digest": "absent"
        },
        {
          "path": "src/dobject.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:8dd5ffc95ce9317fa613816fbf2bf45353b41e6a6c53ca52c14aaa7f0ae26e5d",
          "index_digest": "sha256:8dd5ffc95ce9317fa613816fbf2bf45353b41e6a6c53ca52c14aaa7f0ae26e5d",
          "worktree_digest": "sha256:cbcf3c50424334d33e42455a6071da8472d0c9919e253dd388cd2c43b5d33e19",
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
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:c712823613edda48f9e892d9e53bec7ba0dbaf6d6a28190cea22f4d77a14e72c",
          "index_digest": "sha256:c712823613edda48f9e892d9e53bec7ba0dbaf6d6a28190cea22f4d77a14e72c",
          "worktree_digest": "sha256:2972d6a550b47fa8c1dc910776138e770421cd8b1e834ec25bec67a90e866d31",
          "untracked_digest": "absent"
        },
        {
          "path": "src/info.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:1752b158ecd6634cbfd64df0ddf428686cf34402342a9200a7b85a600eb581a3",
          "index_digest": "sha256:1752b158ecd6634cbfd64df0ddf428686cf34402342a9200a7b85a600eb581a3",
          "worktree_digest": "sha256:607916d4345d5cd86444efe2ffbd7da9d717b9046ff00e97ec0008c72a914fd0",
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
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:f2917caa59a47c4350fbd45fc48b00a8304caa0630ab3fb68094a6997093adb2",
          "index_digest": "sha256:f2917caa59a47c4350fbd45fc48b00a8304caa0630ab3fb68094a6997093adb2",
          "worktree_digest": "sha256:a85737e46771228105cb823dfeb7704c89f79db47bb5856505c2c87c9a29621b",
          "untracked_digest": "absent"
        },
        {
          "path": "src/thingdef/thingdef.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:2b7ec9881b77889a59ea3fe73e228c00b25eefb98d1f0728568bae88ebed164b",
          "index_digest": "sha256:2b7ec9881b77889a59ea3fe73e228c00b25eefb98d1f0728568bae88ebed164b",
          "worktree_digest": "sha256:7952863f17cda844ae51b3e18443055e87767c9c8d3d55e52f3a7cb12a193f36",
          "untracked_digest": "absent"
        }
      ]
    },
    "acceptance_criteria": [
      "Same answers as parent walk, including loading, placeholders, teardown and reload",
      "No actor/order/RNG/wire changes",
      "Measurable query and workload benefit before retention"
    ],
    "primary_symbols": [
      {
        "symbol": "PClass::IsAncestorOf",
        "file": "src/dobjtype.h",
        "lines": "163-172",
        "role": "Query fast path"
      },
      {
        "symbol": "ClassReg::RegisterClass",
        "file": "src/dobjtype.cpp",
        "lines": "182-195",
        "role": "Invalidate hierarchy"
      },
      {
        "symbol": "PClass::CreateDerivedClass",
        "file": "src/dobjtype.cpp",
        "lines": "273-344",
        "role": "Invalidate new/reparented classes"
      },
      {
        "symbol": "PClass::FindClassTentative",
        "file": "src/dobjtype.cpp",
        "lines": "362-402",
        "role": "Invalidate placeholders"
      },
      {
        "symbol": "FActorInfo::StaticSetActorNums",
        "file": "src/info.cpp",
        "lines": "147-156",
        "role": "Build after DECORATE and Dehacked"
      }
    ],
    "related_symbols": [
      {
        "symbol": "PClass::StaticFreeData",
        "relationship": "lifecycle",
        "relevance": "Invalidate before deletion"
      },
      {
        "symbol": "DObject::IsKindOf",
        "relationship": "CALLS",
        "relevance": "Actor/inventory and iterator consumers"
      },
      {
        "symbol": "PClass::IsDescendantOf",
        "relationship": "CALLS",
        "relevance": "Script and renderer consumers"
      }
    ],
    "execution_path": [
      "Load native classes -> DECORATE -> Dehacked replacements -> StaticSetActorNums -> build immutable intervals",
      "Gameplay IsKindOf/IsDescendantOf -> IsAncestorOf -> interval or original parent walk",
      "Class mutation/deletion -> invalidate globally before changing hierarchy"
    ],
    "pdg_constraints": [],
    "architectural_patterns": [
      {
        "pattern": "Transient metadata with old-path fallback",
        "example_location": "src/dobjtype.h:PClass",
        "usage_guidance": "Class metadata only, no actor/save/network representation changes"
      }
    ],
    "files_to_modify": [
      {
        "file": "src/dobjtype.h",
        "symbols": [],
        "intended_change": "Ancestry index integration"
      },
      {
        "file": "src/dobjtype.cpp",
        "symbols": [],
        "intended_change": "Ancestry index integration"
      },
      {
        "file": "src/info.cpp",
        "symbols": [],
        "intended_change": "Ancestry index integration"
      },
      {
        "file": "src/class_ancestry.h",
        "symbols": [],
        "intended_change": "Ancestry index integration"
      }
    ],
    "tests": [
      {
        "file": "tools/test-class-ancestry.cpp",
        "scenarios": [
          "All-pairs parent-walk comparison on randomized trees and forests",
          "Cycles, external parents, duplicate nodes, empty inputs and 200000-deep chain",
          "Reparent after invalidation then rebuild",
          "Repeated and random query microbenchmarks"
        ]
      },
      {
        "file": "tools/benchmark-sound-channels.py",
        "scenarios": [
          "Warmup105, all eligible monsters activated, Windows session muted, no input, no concurrent builds",
          "Same old/new state/RNG traces in deterministic sound-disabled regression fixture; separate sound-enabled performance runs",
          "Runtime oracle checks under CLASS_ANCESTRY_VALIDATE"
        ]
      }
    ],
    "verification_commands": [
      "powershell -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "python tools/benchmark-sound-channels.py --exe build/cpp26/zandronum.exe --commands build/sf227-20261003-132936/commands.json --ini build/cpp26/zandronum-Aiur850.ini --tics 2100 --warmup 105 --mute-helper build/tests/mute-test-process.exe --label ancestry-candidate"
    ],
    "risks": [
      "IsAncestorOf CRITICAL, 102 graph dependents plus unresolved receivers",
      "Class metadata fields must not disturb static aggregate initializers",
      "Initialization and teardown are serialized; render/network workers must only observe completed immutable metadata"
    ],
    "assumptions": [
      "All ParentClass assignments are the three verified dobjtype.cpp sites; search before final review",
      "StaticSetActorNums follows FinishDehPatch at d_main.cpp:3057-3059"
    ],
    "open_questions": [
      "Size of repeatable end-to-end improvement; discard if absent",
      "Native Vulkan architecture and implementation remain subsequent authorized work"
    ],
    "avoid": [
      "No global per-query mutation or lazy cache writes",
      "No class-ID/network-index reorder",
      "No recursive construction on unbounded hierarchy",
      "Do not keep the rejected iterator-local memoization"
    ]
  }
}
```

## 12. Assumptions and Open Questions

See pack. This is an additional candidate discovered after the initial hotpath plan. Earlier manually controlled or compiler/index-overlapped timings are not accepted A/B evidence. Native Vulkan remains outstanding.

## 13. Definition of Done

Correctness oracle and lifecycle checks pass; retained index shows benefit in representative query tests and repeated workload measurements; January compatibility and x64 normal/profile builds pass, source committed/pushed. Does not mark Vulkan work complete.

