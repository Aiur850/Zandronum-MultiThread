# GitNexus Engineering Plan: NUTS sprite light lookup

> Deep performance plan. Evidence at f9236a2; current index refreshed with --index-only --pdg, runner 1.6.12/schema 4. Source-weighted because named GL symbols are unresolved by the graph.
> Schema-2 provenance and dirty-state snapshot are embedded below. Existing collision-allocation experiment is included in the dirty snapshot.

## 1. Objective
Preserve appearance and gameplay while reducing the client rendering bottleneck reproduced with NUTS, BYOC and Multi Runes at 1920x1080.

## 2. Current Behaviour
[verified] gl_GetSpriteLight traverses both subsector light lists for each sprite/decal, computes distance, applies filters, sums RGB and then desaturates (src/gl/scene/gl_spritelight.cpp:66-141).
[verified] Current controlled client capture averaged 107.38 ms per render_view; disabling only sprite lighting in an isolated diagnostic reduced it to about 11 ms. This is diagnostic evidence, not a retained visual-setting change.

## 3. Relevant Architecture
[verified] Main view, save picture and camera textures all call RenderViewpoint (src/gl/scene/gl_scene.cpp:1073,1100,1328). Camera texture updates precede the main view at 1047. ProcessScene at 822 executes scene drawing synchronously. GetRadius reads active state/current intensity (src/gl/dynlights/gl_dynlight.h:78-79); UpdateLocation mutates positions/links from Tick and SetOffset (src/gl/dynlights/a_dynlight.cpp:332-399).

## 4. GitNexus Findings
[graph] query/context/impact could not resolve gl_GetSpriteLight or RenderViewpoint; UNKNOWN is unresolved impact, not safe. Cluster/process resources were consulted but their bounded inventory does not cover these paths. Source confirms gl_SetSpriteLight and GLDecal use the light function, and the three view callers above use RenderViewpoint. The earlier collision iterator impact was CRITICAL (160 reachable symbols); only its overflow-array initialization is changed in the pending experiment.

## 5. Statement-Level PDG Findings
[graph] flows(out) identified initialization at 69, RGB accumulation at 119 and desaturation at 134. The bounded controls result covered other functions, so it does not establish completeness of this function's guards.
[verified] Preserve dormant/self/line-side checks, strict dist<radius, positive fraction, light ordering and desaturation. Source is authoritative for these constraints.

## 6. Proposed Changes
Adapt the earlier tree's ordered light grid, retaining original evaluation for candidates. Small lists (<=64) traverse directly. Cache per subsector only within a RenderViewpoint scope. Merge regular and oversized entries by original insertion order. Conservative cell coverage uses unsigned fixed-coordinate wrap and rounding padding. Large/invalid radius lights stay in the fallback list. Outside a scope, use original traversal. No worker or visual-quality change.

## 7. Implementation Sequence
1. Publish this plan, preserving the pending verified collision experiment.
2. Add grid/scope helpers and integrate gl_GetSpriteLight and RenderViewpoint after impact/source checks.
3. Extract old/current functions and exercise equivalence, cache boundaries and sanitizers.
4. Compare isolated live clients with all lighting enabled, same INI/mods and server; repeat. Retain only a useful measured improvement.
5. Document evidence/limits; build both variants, run compatibility/profile checks; graph-gate commits and push; update package.

## 8. Test Strategy
Use the earlier 360000-case differential fixture adapted to this source and /fp:precise C++26 compiler. Add out-of-scope and nested scopes. Include cell edges, huge/invalid radii, both lists and view-to-view mutations. Run ASan/UBSan with wrap semantics for the engine's pre-existing signed fixed-point subtraction. All-monster runtime captures check activation and authentication. Earlier collision candidate already passed native/ASan tests and 6x700 matching monster/RNG traces; median thinker time 31.777 -> 30.926 ms (2.68%).

## 9. Risk and Impact Analysis
[inferred] Main risk is stale cache data or changed float accumulation order. Bound ownership to the current synchronous view, clear on both entry/exit, and keep exact candidate order/equations. Nested scope entry discards outer caches; queries after nested exit rebuild them. No light iterator can span a nested view because the lighting function calls only scalar math/line-side helpers. Broader mod/portal coverage remains a runtime limitation.

## 10. Files Expected to Change
Production: src/gl/scene/gl_spritelight.cpp, src/gl/scene/gl_scene.cpp, new src/gl/scene/gl_lightgrid.h. Validation: new tools/make-sprite-light-test.py and results/report. Existing src/p_maputl.cpp and collision fixture remain part of the measured pending work.

## 11. Reusable Implementation Context
```json
{
  "implementation_context": {
    "task_summary": "Preserve full OpenGL sprite lighting while avoiding irrelevant distant-light scans on NUTS.",
    "acceptance_criteria": [
      "Bitwise light colors and return values match fixtures",
      "Live normal-lighting client render cost improves repeatedly",
      "January compatibility preserved",
      "No user INI/mod edits"
    ],
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "f9236a2f7c7a3a4658ac3ef4d08a9d40181fd386",
      "generated_plan_path": "docs/plans/2026-10-03-gitnexus-plan-nuts-sprite-light-lookup.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "a0b05137f6100776b29b03908cb6c3e59288b9da1495017a765f8ccf8e2aebab"
      },
      "cited_path_manifest": [
        {
          "path": "src/gl/dynlights/a_dynlight.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:3a34f766df0146aed7a135313f1b401349a14679c826ab4c942ad6024a188a2f",
          "index_digest": "sha256:3a34f766df0146aed7a135313f1b401349a14679c826ab4c942ad6024a188a2f",
          "worktree_digest": "sha256:c40679bfc2bdba092ffe31d10fb96a570bf677679875ea6341da7501e04cbac1",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/dynlights/gl_dynlight.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:0c58f0c7d08cc1abbabafd1141707922a9b0d61e109555cdd6bd60798061ec4e",
          "index_digest": "sha256:0c58f0c7d08cc1abbabafd1141707922a9b0d61e109555cdd6bd60798061ec4e",
          "worktree_digest": "sha256:1eaa303e99876da5aaada175a3acb03e1f8e8a446cc038baedf3e9a9e65d3baf",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/scene/gl_scene.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:d808336a7fa24e4faedbab4b24c86a9f234ab959a397145af8a8fdf8151983e4",
          "index_digest": "sha256:d808336a7fa24e4faedbab4b24c86a9f234ab959a397145af8a8fdf8151983e4",
          "worktree_digest": "sha256:e143d994dca5f1b93b451684d36d849ef66821a4a5101a5f71a260a3f8d0e631",
          "untracked_digest": "absent"
        },
        {
          "path": "src/gl/scene/gl_spritelight.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:21134ff0b19b511702f515f9f99e0be5f31c83c8f6dcec402a2b0cbb71e53e2d",
          "index_digest": "sha256:21134ff0b19b511702f515f9f99e0be5f31c83c8f6dcec402a2b0cbb71e53e2d",
          "worktree_digest": "sha256:451a699e16d5421a0e43a22e92432a3c5480d68bb88163805b74d78071a9a979",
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
          "head_digest": "sha256:d0bb23112ea1efc7939337e4bb300aeee2cdf577721aad82500a1415f60d206b",
          "index_digest": "sha256:d0bb23112ea1efc7939337e4bb300aeee2cdf577721aad82500a1415f60d206b",
          "worktree_digest": "sha256:2612ed136d94b01c45bb7afa08b18c2edc7dbb894b5de0481e111178f9a1535b",
          "untracked_digest": "absent"
        },
        {
          "path": "tools/make-collision-allocation-test.py",
          "object_kind": {
            "head": "absent",
            "index": "absent",
            "worktree": "absent",
            "untracked": "regular"
          },
          "state": "untracked",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "absent",
          "index_digest": "absent",
          "worktree_digest": "absent",
          "untracked_digest": "sha256:e1a297e1484e15dc093118eeaa3b1cf5ae0193f4ecf9189aa1026f72306cde34"
        }
      ]
    },
    "primary_symbols": [
      {
        "symbol": "gl_GetSpriteLight",
        "file": "src/gl/scene/gl_spritelight.cpp",
        "lines": "66-141",
        "role": "Ordered light accumulation"
      },
      {
        "symbol": "FGLRenderer::RenderViewpoint",
        "file": "src/gl/scene/gl_scene.cpp",
        "lines": "887-970",
        "role": "Synchronous view boundary"
      }
    ],
    "related_symbols": [
      {
        "symbol": "ADynamicLight::GetRadius",
        "relationship": "CALLS",
        "relevance": "Read-only radius from current intensity"
      },
      {
        "symbol": "FBlockThingsIterator",
        "relationship": "adjacent measured candidate",
        "relevance": "Pending three-constructor change, keep only measured gain"
      }
    ],
    "execution_path": [
      "Camera textures render before main viewpoint",
      "Begin cache scope",
      "Build per-subsector candidate lookup on first sprite/decal query",
      "Merge small-radius cell entries and large lights in original list order",
      "Original lighting equation/filter/desaturation",
      "Clear cache at view exit"
    ],
    "pdg_constraints": [
      {
        "description": "out flows from initialization through ordered RGB sums into desaturation",
        "affected_statements": [
          "src/gl/scene/gl_spritelight.cpp:69",
          "src/gl/scene/gl_spritelight.cpp:119",
          "src/gl/scene/gl_spritelight.cpp:134"
        ],
        "implementation_consequence": "Do not reorder contributing lights or change float operations."
      }
    ],
    "architectural_patterns": [
      {
        "pattern": "View-local scope around synchronous renderer",
        "example_location": "src/gl/scene/gl_scene.cpp:887",
        "usage_guidance": "Clear between main/camera/save-picture views; fallback outside scope."
      }
    ],
    "files_to_modify": [
      {
        "file": "src/gl/scene/gl_spritelight.cpp",
        "symbols": [
          "gl_GetSpriteLight"
        ],
        "intended_change": "Ordered spatial candidates and private cache/iterator helpers"
      },
      {
        "file": "src/gl/scene/gl_scene.cpp",
        "symbols": [
          "FGLRenderer::RenderViewpoint"
        ],
        "intended_change": "Add cache scope"
      },
      {
        "file": "src/gl/scene/gl_lightgrid.h",
        "symbols": [
          "FOrderedLightGrid",
          "FScopedSpriteLightCache"
        ],
        "intended_change": "New bounded-radius cell lookup and scope declaration"
      }
    ],
    "tests": [
      {
        "file": "tools/make-sprite-light-test.py",
        "scenarios": [
          "360000 original/current comparisons",
          "0/64/65 node threshold",
          "two lists and original order",
          "subtractive/dormant/self/side filters",
          "desaturation",
          "wrapped coordinates and radius boundary",
          "zero/negative/NaN/infinite/large radii",
          "changed lights across views",
          "out-of-scope and nested view fallback"
        ]
      }
    ],
    "verification_commands": [
      "python tools/make-sprite-light-test.py (new generator)",
      "clang-cl /O2 /fp:precise /EHsc /std:c++latest /Isrc build/sprite-light-test.cpp",
      "powershell -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "python build/run-nuts-client-profile.py (existing isolated harness; baseline then candidate, no lighting overrides)",
      "python tools/benchmark-network.py --exe build/cpp26/zandronum.exe --iwad C:/Codex/wad_pk3_development/doom2.wad --count 1000 --reconfigure"
    ],
    "risks": [
      "Graph symbol resolution incomplete; source confirmation required",
      "Cached pointers must never outlive view",
      "No bitwise-equivalence claim for every possible mod",
      "Desktop live combat is not deterministic rendering replay"
    ],
    "assumptions": [
      "Light fields/lists stable within synchronous view: confirmed GetRadius is read-only, updates occur in actor Tick/SetOffset; no game/network tick in inspected GL paths",
      "Private all-monster activation is stress workload, not exact user fight"
    ],
    "open_questions": [
      "Exact cause of user sub-1-FPS episode still unproven; automated baseline ~7 rendered frames/s"
    ],
    "avoid": [
      "Do not disable visual effects in delivered build",
      "Do not change mod code, protocols, version string or actor order",
      "Do not introduce lighting workers or GL calls off owner",
      "Do not change glFinish presentation in this pass",
      "Do not repeat full repository discovery"
    ]
  }
}
```

## 12. Assumptions and Open Questions
[assumed] The automated stationary fight represents an important part of the user's client slowdown; it reproduced ~7 FPS, not the reported sub-1-FPS episode. Exact camera/weapon effects may differ. No universal smoothness or 60-FPS guarantee. Defer presentation changes, actor parallelism and mod optimization. User previously authorized ordinary Windows plan writes if the required Linux atomic writer fails.

## 13. Definition of Done
Normal-lighting performance gain reproduced; bitwise fixture/sanitizer checks pass; no visual setting or protocol changes; normal/detail x64 artifacts and package updated; source/tests/report committed and pushed; graph receipt current and working tree clean.
