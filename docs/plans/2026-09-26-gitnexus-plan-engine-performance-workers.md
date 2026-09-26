# GitNexus Engineering Plan

> Task: Implement the proposed serial actor optimizations and additional engine workers.
> Evidence verified at commit 8dec1bffe253cdd3768f80a41f6d63c546f0cf91; typed index and CLI current, schema 4 GitNexus 1.6.12. MCP prose incorrectly reports six commits behind.
> Evidence provenance schema 2; exact generated plan path excluded. Full digest and sorted manifest in section 11.

## 1. Objective
Preserve gameplay and January Zan 3.3 interoperability while reducing owner-thread work. Implement all suggested areas where a safe, useful seam exists; measure and report unsuccessful candidates honestly.

## 2. Current Behaviour
[verified] Actor iteration is serial and supports same-tic fresh thinkers (`src/dthinker.cpp`). Collision iteration preserves first encounter order with ten inline hash entries (`src/p_local.h:334`, `src/p_maputl.cpp:873`). Sight consumes visibility RNG before geometry (`src/p_sight.cpp:681`).
[verified] Normal planes already use immutable raster snapshots (`src/r_parallel.cpp:51`). Walls and tilted spans retain global scratch state (`src/r_segs.cpp:1054`, `src/r_plane.cpp:363`).
[verified] Light setup mixes CPU math and GL state (`src/gl/dynlights/gl_dynlight1.cpp:171`); texture scaling owns input/output buffers (`src/gl/textures/gl_hqresize.cpp:168`). Network recipient selection and packet flushes occur on owner (`src/network/netcommand.cpp:300`).

## 3. Relevant Architecture
[graph] Clusters include Scene, Textures, Dynlights and gameplay modules; process resource includes sight and server command paths.
[verified] Existing fork/join renderer and ordered network worker provide the ownership patterns. Preserve their lifetime and ordering contracts.

## 4. GitNexus Findings
[graph] impact(FBlockThingsIterator, upstream): CRITICAL, 160 dependencies, 115 direct file importers. Rebuild every direct consumer; test iterator output and whole-engine state.
[graph] impact(wallscan): LOW, direct call_wallscan, maskwallscan, wallscan_striped; transitive transmaskwallscan. Preserve all callers through unchanged signature and fallback.
[graph] impact(scaleNxHelper): LOW, direct gl_CreateUpsampledTextureBuffer. Preserve ownership and output dimensions.
[graph] impact(gl_SetupLight) and impact(sendCommandToClients): UNKNOWN, not unused. Source confirms flat/wall callers and protocol generator dispatch. Compiler and runtime checks must cover these edges.

## 5. Statement-Level PDG Findings
[graph] gl_dynlight1.cpp controls show radius/distance/side/visibility rejection before light output; subtractive branch changes blend equation and RGB. Bounded query was partial; source verifies complete function.
[graph] netcommand.cpp flows(flags): incoming flags feed default filtering before recipient iteration (three edges).
[graph] P_CheckPosition overloaded symbol PDG anchor did not resolve; file-wide result is too broad. No inferred PDG edges are claimed. [verified] Current source establishes callback and validcount ordering; retain it.

## 6. Proposed Changes
1. Instrument optional benchmark scope around serial collision/sight and count hash growth; collect deterministic actor-state evidence without affecting normal play.
2. Optimize FBlockThingsIterator storage/hash costs from measured evidence, retaining exact returned sequence and nested-iterator isolation. Optimize only verified redundant serial sight calculations; no cross-tic result caching.
3. Extend wallscan and R_MapTiltedPlane with captured inputs and disjoint raster work. Keep texture acquisition, lighting setup, NetUpdate and shared state on owner. Preserve existing quirks and alias fallback.
4. Split gl_SetupLight into owner snapshot, pure calculation, owner application; batch multipass flat lighting first, retaining draw order. Extend other lighting paths only after source verification.
5. Introduce value-only server serialization jobs where generated command fields can be frozen safely. Keep recipients, actor bookkeeping, flushes and connection state on owner; exact packet-byte equivalence required. If per-command dispatch is too small, batch at existing boundaries.
6. Parallelize owned texture scaling in disjoint ranges, preserve filter halo/border semantics and owner initialization. Cover scale and HQ paths as eligible; no GL or texture cache access on workers.

## 7. Implementation Sequence
1. Save baseline and add optional actor profiling/state verification; build and run all-monster workload.
2. Implement measured serial actor/collision/sight improvements; exact behavior regression and paired timing.
3. Implement software wall and slope batches; original-kernel pixel comparisons and representative map tests.
4. Implement CPU light batches; original numeric output and ordered GL submission validation.
5. Implement eligible serialization batching; byte/order/flush and January interoperability tests.
6. Implement texture transform batches; exact output including borders/alpha and load-time benchmarks.
7. Full build, combined regressions, isolated paired performance runs, documentation and x64 package; commit and push each coherent step.

## 8. Test Strategy
[verified] Existing tools/benchmark-monsters.py activates every living monster and checks missing=0. Extend for baseline/new serial actor comparisons rather than toggling network worker alone.
Use temporary copies of user INI at 1920x1080; keep original hash unchanged. Run validation separately from timing. Compile extracted original kernels as independent reference tests, plus sanitizer component checks. Exercise empty/small/large jobs, duplicate/alias fallbacks and worker reuse.
Run existing network packet equality and official January client/server interoperability harnesses. Actor-state comparisons must exclude pointer addresses and include stable RNG/position/state evidence.

## 9. Risk and Impact Analysis
Critical collision header importers span all gameplay, prediction, map setup and rendering modules (115 files); full rebuild accounts for these dependencies, exact iterator and actor tests cover semantics. No public signatures or order changes.
Network and light graph gaps remain unresolved by graph alone; verify source, compile database and instrumentation. Batch overhead, floating point contraction, scratch lifetime and texture self-aliasing require measured thresholds and fallbacks.

## 10. Files Expected to Change
Collision: src/p_local.h, src/p_maputl.cpp; sight: src/p_sight.cpp; profiling: src/dthinker.cpp and new helper.
Software: src/r_segs.cpp, src/r_plane.cpp, src/r_parallel.cpp and pure kernel headers.
Lighting: src/gl/dynlights/gl_dynlight1.cpp, src/gl/scene/gl_flats.cpp and declarations.
Network: src/network/netcommand.cpp and protocolspec/generator/codegenerator.py, with generated outputs built normally.
Texture: src/gl/textures/gl_hqresize.cpp and pure helpers. Tests/tools/docs as required.

## 11. Reusable Implementation Context
```json
{
  "implementation_context": {
    "task_summary": "Serial actor optimization and additional engine workers",
    "acceptance_criteria": [
      "All proposed areas investigated and implemented where correctness and useful granularity are demonstrated",
      "Actor tick order, RNG order, collision callback order, protocol bytes and January compatibility preserved",
      "Windows x64 build and measured comparisons; no unmeasured speedup claims",
      "Existing network worker retained; user INI unchanged; commits pushed"
    ],
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "8dec1bffe253cdd3768f80a41f6d63c546f0cf91",
      "generated_plan_path": "docs/plans/2026-09-26-gitnexus-plan-engine-performance-workers.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "1d7de98c3d13962a048c3aa44979f75ad23cfce4034f6cea09514e6ee119ce1c"
      },
      "cited_path_manifest": [
        {
          "path": "protocolspec/generator/codegenerator.py",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:eea57add2453f2e0a83d763f94979fe674c34ba5e251cf2cda37a40b19f13968",
          "index_digest": "sha256:eea57add2453f2e0a83d763f94979fe674c34ba5e251cf2cda37a40b19f13968",
          "worktree_digest": "sha256:e944cea9ef7d684a128dc22e3ba472dd9aaa414b866fa4372311f7270a7988d4",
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
          "head_digest": "sha256:d888fca0e45071f0cc933d2c8535560c01dce4257ee7813d4d0879b29bf8c476",
          "index_digest": "sha256:d888fca0e45071f0cc933d2c8535560c01dce4257ee7813d4d0879b29bf8c476",
          "worktree_digest": "sha256:1fd49bbf093a7f7cc02eac1ec7fdd73a94b6d47bc15c2ea7eecea2a8787c0649",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/dynlights/gl_dynlight1.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:68e46c3b75d73f8bc158a36950da10b9219f5094e3da67ec6296ddea821ea5ac",
          "index_digest": "sha256:68e46c3b75d73f8bc158a36950da10b9219f5094e3da67ec6296ddea821ea5ac",
          "worktree_digest": "sha256:8c5ce49932c43c57749cb1bef5324c6518464168558cd76ad4d207385eded421",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/scene/gl_flats.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:a5096d1ba6fb746a60fd9bf51cac3283bce14e3f5a59e444acf76da326e53e6f",
          "index_digest": "sha256:a5096d1ba6fb746a60fd9bf51cac3283bce14e3f5a59e444acf76da326e53e6f",
          "worktree_digest": "sha256:832e6447837103e7d52d6cc9614897bfa188dbd3a9bcc0ba471d483f4667514a",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/textures/gl_hqresize.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:1954e31fea53e02e8a8bae5f7d027d3ec9eb252a373e2656a938d713a02a4791",
          "index_digest": "sha256:1954e31fea53e02e8a8bae5f7d027d3ec9eb252a373e2656a938d713a02a4791",
          "worktree_digest": "sha256:5d2831d658298fe791f731006cd3f8ea83e813c521a6dc8b7ea69ef04b81bcf7",
          "untracked_digest": "absent"
        },
        {
          "path": "src/network/netcommand.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:0e8f93eda3133e1a15f1511dc1d53a0f88fe067d39017dc1f04f160cd5a366e0",
          "index_digest": "sha256:0e8f93eda3133e1a15f1511dc1d53a0f88fe067d39017dc1f04f160cd5a366e0",
          "worktree_digest": "sha256:8a52ee9469eb5efdf6e71a08ec4240d330abc392b2b1e0773dadd505df19125c",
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
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:583a35587b4abf53f1ca376efcc2f5a3340e4624e66042096e6211145f045c7f",
          "index_digest": "sha256:583a35587b4abf53f1ca376efcc2f5a3340e4624e66042096e6211145f045c7f",
          "worktree_digest": "sha256:541408f4ebebd684e47bf25d882c908513ef7a5f4799ad8af7c961c90dee3e28",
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
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:c1c5b58dbdcea7cebaaba0c66a6955f134feb63b0d13bb8476ff8b60109f67ff",
          "index_digest": "sha256:c1c5b58dbdcea7cebaaba0c66a6955f134feb63b0d13bb8476ff8b60109f67ff",
          "worktree_digest": "sha256:9ff471fd62ac4f5f1603fe6ba107614f086b64b35c1565e9d51d6a1c64c26e0a",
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
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:2aabc0d9340cc5c3f5a6ab8d046322dbbe4c2312e173d3ba10e6fc2bc102b7d3",
          "index_digest": "sha256:2aabc0d9340cc5c3f5a6ab8d046322dbbe4c2312e173d3ba10e6fc2bc102b7d3",
          "worktree_digest": "sha256:8ae52e51899e7498093a4e21b0e67b06c4894b08b7b61939e7d5b5f60c934b17",
          "untracked_digest": "absent"
        },
        {
          "path": "src/r_parallel.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:3439af31c1711ba3f99d12251fe0926de90bf6d0cb9e2eeb589cc1a1d2db6740",
          "index_digest": "sha256:3439af31c1711ba3f99d12251fe0926de90bf6d0cb9e2eeb589cc1a1d2db6740",
          "worktree_digest": "sha256:3439af31c1711ba3f99d12251fe0926de90bf6d0cb9e2eeb589cc1a1d2db6740",
          "untracked_digest": "absent"
        },
        {
          "path": "src/r_plane.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:e355a5960b7f230feb2b6d1428987d24905a5d68e7d11ca2ce8eec8dbd5ece25",
          "index_digest": "sha256:e355a5960b7f230feb2b6d1428987d24905a5d68e7d11ca2ce8eec8dbd5ece25",
          "worktree_digest": "sha256:6466cde50a2e3deb73dc6646671d9378a964aaa327b317a86e9f75dae2e2e5a5",
          "untracked_digest": "absent"
        },
        {
          "path": "src/r_segs.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "unstaged",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:0b2149bce1c2541ba6d09aef707217981c4788752bcf87f20ab9f252a3b7b287",
          "index_digest": "sha256:0b2149bce1c2541ba6d09aef707217981c4788752bcf87f20ab9f252a3b7b287",
          "worktree_digest": "sha256:27415d13280a109392aa642bbc55a6c78293b39cdec3210500dc441cab3a9c24",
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
          "head_digest": "sha256:361641a18085761d2710ee9b379055f4f8653d9d356f6fcf394ff4c068332a2e",
          "index_digest": "sha256:361641a18085761d2710ee9b379055f4f8653d9d356f6fcf394ff4c068332a2e",
          "worktree_digest": "sha256:30a80aae76870169f6d01ae54f018e727bd3a096d6de59806f7b7bd3e8a6c0bc",
          "untracked_digest": "absent"
        }
      ]
    },
    "primary_symbols": [
      {
        "symbol": "FBlockThingsIterator",
        "file": "src/p_local.h",
        "role": "serial collision storage"
      },
      {
        "symbol": "R_MapTiltedPlane",
        "file": "src/r_plane.cpp",
        "role": "slope rasterization"
      },
      {
        "symbol": "wallscan",
        "file": "src/r_segs.cpp",
        "role": "wall rasterization"
      },
      {
        "symbol": "gl_SetupLight",
        "file": "src/gl/dynlights/gl_dynlight1.cpp",
        "role": "pure light preparation"
      },
      {
        "symbol": "sendCommandToClients",
        "file": "src/network/netcommand.cpp",
        "role": "serialization ordering"
      }
    ],
    "related_symbols": [
      {
        "symbol": "scaleNxHelper",
        "relationship": "CALLS",
        "relevance": "owned texture transforms"
      },
      {
        "symbol": "P_CheckSight",
        "relationship": "actor dependency",
        "relevance": "serial sight geometry"
      }
    ],
    "execution_path": [
      "Actor ticks and state mutations on owner",
      "Capture immutable values",
      "Workers calculate independent outputs",
      "Owner joins and commits in original order"
    ],
    "pdg_constraints": [
      {
        "description": "Light rejection precedes GL state changes; subtractive and desaturated branches preserved",
        "affected_statements": [
          "src/gl/dynlights/gl_dynlight1.cpp:186",
          "src/gl/dynlights/gl_dynlight1.cpp:215"
        ],
        "implementation_consequence": "Split calculation from GL submission"
      },
      {
        "description": "Recipient flags adjusted before iteration",
        "affected_statements": [
          "src/network/netcommand.cpp:307"
        ],
        "implementation_consequence": "Snapshot recipients on owner; preserve flush/order boundaries"
      }
    ],
    "architectural_patterns": [
      {
        "pattern": "Synchronous worker batches of immutable snapshots",
        "example_location": "src/r_parallel.cpp",
        "usage_guidance": "Owner maps, workers write disjoint outputs and join before reuse"
      }
    ],
    "files_to_modify": [
      {
        "file": "protocolspec/generator/codegenerator.py",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/dthinker.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/gl/dynlights/gl_dynlight1.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/gl/scene/gl_flats.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/gl/textures/gl_hqresize.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/network/netcommand.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/p_local.h",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/p_maputl.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/p_sight.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/r_parallel.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/r_plane.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "src/r_segs.cpp",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "tools/benchmark-monsters.py",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      },
      {
        "file": "tools/build-windows-cpp26.ps1",
        "symbols": [],
        "intended_change": "Relevant profiled optimization or validation seam"
      }
    ],
    "tests": [
      {
        "file": "tests/engine_work_test.cpp",
        "scenarios": [
          "Exact output/order against original serial implementation",
          "Small/empty/large batches, worker reuse, alias fallbacks",
          "Geometry and collision duplicate cases"
        ]
      },
      {
        "file": "tools/benchmark-monsters.py",
        "scenarios": [
          "All 23241 monsters activated; deterministic seed; compare actor state and timing"
        ]
      },
      {
        "file": "tools/benchmark-renderer.py",
        "scenarios": [
          "1920x1080 temporary INI, software and GL, validation separate from timing"
        ]
      },
      {
        "file": "tools/test-renderer-compatibility.py",
        "scenarios": [
          "Official January client/server both directions"
        ]
      }
    ],
    "verification_commands": [
      "powershell -NoProfile -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "python tools/benchmark-monsters.py --help",
      "python tools/benchmark-renderer.py --help",
      "python tools/test-renderer-compatibility.py --help"
    ],
    "risks": [
      "CRITICAL collision header: 115 direct file dependencies, all rebuilt",
      "UNKNOWN generated network/light edges: source and compiler authoritative",
      "Task overhead can exceed saved work; threshold or serial default when measurements require",
      "Texture aliasing, lazy initialization, reentrancy and GL owner affinity"
    ],
    "assumptions": [
      "Baseline build/assets exist: inspect before benchmark",
      "Current INI remains 1920x1080: check copied config",
      "PDG cannot resolve all C++ overloads: source verify constraints"
    ],
    "open_questions": [
      "Measured workload dominance and profitable batch thresholds",
      "Generated serialization eligibility for value-only snapshots; live actor/name fields must stay owner"
    ],
    "avoid": [
      "Do not repeat completed repository discovery",
      "Do not reorder actors, RNG, collision callbacks or reliable packets",
      "Do not run OpenGL, actor callbacks or lazy texture initialization on workers",
      "Do not change runtime version, protocol command numbering or user INI",
      "Do not reintroduce failed actor sight threading"
    ]
  }
}
```

## 12. Assumptions and Open Questions
[inferred] Collision hash allocation is a candidate, not a measured bottleneck. Profile before selecting capacity or reuse.
[assumed] Existing baseline executable and assets are usable; verify their presence. User settings disable HQ resize, so texture changes may improve optional loading only.
Unknown: command snapshots may require owner conversion before worker eligibility; do not move live actor pointers to workers. No promise of speedup for every candidate. Unsafe or slower candidates must be documented, not enabled to satisfy a checklist.

## 13. Definition of Done
All seven steps accounted for with implementation or measured/verified limitation; no silent omissions. Windows x64 C++26 build, original INI intact, January protocol compatibility, packet/raster/actor regression checks, paired timing evidence, updated documentation/package, GitNexus change analysis and pushed commits. Performance claims distinguish component time from whole-game FPS.
