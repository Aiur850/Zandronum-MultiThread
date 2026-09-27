# Play session profiling

## 1. Objective
Provide opt-in captures of normal play that can guide later measured optimization.

## 2. Current behaviour
[verified] Explicit actor/render/network benchmarks exist, but do not capture arbitrary normal play sessions. D_DoomLoop owns both client and server dispatch.

## 3. Architecture
Add a bounded thread-safe instrumentation core and owner-thread engine bridge. Scope timing is inclusive wall time. A session generation prevents old scopes contaminating restarted captures. Periodic cumulative JSONL checkpoints allow recovery of completed records after forced termination.

## 4. GitNexus findings
[graph] D_Display has D_DoomLoop as caller; TickThinkers has RunThinkers; network_ExecuteOutput has NETWORK_LaunchPacket. Risk LOW for these and the exact five-argument P_CheckPosition. UNKNOWN for D_DoomLoop, RunThinkers, G_Ticker, P_CheckSight and RenderWorkers methods. [verified] Source resolves D_DoomMain entry, P_Ticker thinker dispatch, d_net/sv_main G_Ticker calls, enemy sight calls, worker callback and fork/join dispatch. No claim of complete graph coverage. Index pinned at 615c407, current schema-4 runner 1.6.12, no incomplete receipt reasons.

## 5. PDG findings
[graph] TickThinkers name was ambiguous; bounded file controls query was truncated (12/247), so it does not establish complete dependencies. [verified] Source TickThinkers guards euthanized actors and skips client predicted player, captures next pointer before Tick. Profiler must preserve these and copy class identity before the virtual call.

## 6. Changes
New core/bridge, narrow RAII hooks, launch/console controls, JSONL schema and offline summarizer. Per-thread bounded metric/class aggregation, randomized 1/128 hot-scope sampling, always measured coarse scopes, log2 histogram. Never take engine locks or touch engine state on profiler worker paths. Default disabled.

## 7. Sequence
1. Commit this plan and verify provenance.
2. Implement core/lifecycle and controls.
3. Add source-confirmed instrumentation hooks after impact checks.
4. Build and validate lifecycle, concurrency, deterministic state and overhead.
5. Document, package, graph-review, commit and push.

## 8. Tests
Use copied INI. Validate repeated sessions, normal shutdown, partial final JSONL line, coarse/sampled metric semantics, simultaneous recording/snapshot/stop and generation boundaries. Compare deterministic actor benchmark and profiling overhead without other heavy tasks.

## 9. Risk and impact
Main loop and shared worker header are sensitive despite incomplete graph reach. No locks span measured game work. Stop excludes unfinished scopes rather than waiting. Capture memory has explicit caps. Disk errors stop capture with notice. No protocol changes.

## 10. Files
See files_to_modify and cited manifest below. Existing benchmark/source files in the manifest are read-only evidence unless listed for edits.

## 11. implementation_context
```json
{
  "task_summary": "Opt-in bounded play-session CPU-side instrumentation, without changing gameplay or protocols.",
  "acceptance_criteria": [
    "-playprofile starts capture; playprofile_start [label], playprofile_stop and playprofile_status work at runtime",
    "Unique JSONL session under executable profiles directory; five-second checkpoints and normal-shutdown final record",
    "Frame/tick/render/network/worker scopes plus randomized 1/128 thinker-class, collision and sight sampling",
    "Session records settings, maps, role, build and WAD basenames; no passwords or packet contents",
    "Disabled fast path; bounded storage; synchronized snapshots; stale-generation scopes discarded",
    "Build Windows x64; evaluate capture correctness and overhead; analysis utility handles incomplete final line"
  ],
  "evidence_provenance": {
    "schema_version": 2,
    "head_commit": "615c407247c53f65600c56454e4df2242f450a5b",
    "generated_plan_path": "docs/plans/2026-09-27-gitnexus-plan-play-session-profiling.md",
    "global_dirty_digest": {
      "algorithm": "sha256",
      "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
      "value": "54e1d20d90b3b5dd5014d95256133e8499ea41092bd785dc6da69f738e9c5326"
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
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:154533dbbb11303b87ef1733a28ce0dd18c6adcd22ccd8df5ab61b44203bd29b",
        "index_digest": "sha256:154533dbbb11303b87ef1733a28ce0dd18c6adcd22ccd8df5ab61b44203bd29b",
        "worktree_digest": "sha256:9a768ec62ae0550680c822b4c008634ba4f5305ff3d05325c37f4a84c097fbba",
        "untracked_digest": "absent"
      },
      {
        "path": "src/c_cvars.h",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:b665893290ec2ab134a720db13d3b9eadc3895fbb75de27598cb6fdae256c193",
        "index_digest": "sha256:b665893290ec2ab134a720db13d3b9eadc3895fbb75de27598cb6fdae256c193",
        "worktree_digest": "sha256:fc4762b9c4b106654d768a04403c95a30a06e86a31b72fcc3f7ea4df6a8e5728",
        "untracked_digest": "absent"
      },
      {
        "path": "src/cmdlib.h",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:e32e4dbb4684e1fa367109069e46123a36adfb6880b969ef8c3863f2d974fee3",
        "index_digest": "sha256:e32e4dbb4684e1fa367109069e46123a36adfb6880b969ef8c3863f2d974fee3",
        "worktree_digest": "sha256:066a5f791c052e3f09017f2f278a56337f324edeec14e401bd9e743a5cbcf4e7",
        "untracked_digest": "absent"
      },
      {
        "path": "src/d_main.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:00e1758bdafc8d4afb01be9f967dffa729ad1d88e764485ac244cc866fc28c98",
        "index_digest": "sha256:00e1758bdafc8d4afb01be9f967dffa729ad1d88e764485ac244cc866fc28c98",
        "worktree_digest": "sha256:7a755067523cee57c8f7a1f7ab9abb714ff82f7d3899e3b992dbd67cd5d765ba",
        "untracked_digest": "absent"
      },
      {
        "path": "src/d_net.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:fcf5cd3633546de70ee90e03abe1ad1c82a12705daab5940d018bac89124e218",
        "index_digest": "sha256:fcf5cd3633546de70ee90e03abe1ad1c82a12705daab5940d018bac89124e218",
        "worktree_digest": "sha256:7c4716b54de459a1c727cd3be7fc59e847295ca58285a6113ecd956f666b3b29",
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
        "head_digest": "sha256:f9fed16ceef00e3a5576d9ffb108f711ec19154b0d54d071b2868db3d4f02426",
        "index_digest": "sha256:f9fed16ceef00e3a5576d9ffb108f711ec19154b0d54d071b2868db3d4f02426",
        "worktree_digest": "sha256:50a6509992a7491c1e48d2449b7bda0d5ac4b01c7544811653bdd06f732c03f2",
        "untracked_digest": "absent"
      },
      {
        "path": "src/g_game.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:13af98e7e5cf479c2690a91868e7d3dc7a77b09e81dd576836aa0f13cedd62e7",
        "index_digest": "sha256:13af98e7e5cf479c2690a91868e7d3dc7a77b09e81dd576836aa0f13cedd62e7",
        "worktree_digest": "sha256:45cc0579b48838012b5d5ff096104a848f2e2e5dae7ebb801ad7ef79777fed77",
        "untracked_digest": "absent"
      },
      {
        "path": "src/m_misc.h",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:25a3881ad7bb7b4d3c8d82997c45691e8bc66944a617a36f056dfc0848855f94",
        "index_digest": "sha256:25a3881ad7bb7b4d3c8d82997c45691e8bc66944a617a36f056dfc0848855f94",
        "worktree_digest": "sha256:083cd3c6ab27bda2c5b53e98ee63134740f54b07af5409e4e2d65e53d238949e",
        "untracked_digest": "absent"
      },
      {
        "path": "src/network.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:1b169c48bceb8711f78f2e282ff20bf54ded59fac8b53967a528b0e9e6f8d3b1",
        "index_digest": "sha256:1b169c48bceb8711f78f2e282ff20bf54ded59fac8b53967a528b0e9e6f8d3b1",
        "worktree_digest": "sha256:ab8b340fed9246dfb83c582826c13d708420111df9b815b95e5896bd55f9a789",
        "untracked_digest": "absent"
      },
      {
        "path": "src/p_map.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:893a8a8c211da1680f5d9add8170674f27b1f71c34f74e402e2fb5066ebc276f",
        "index_digest": "sha256:893a8a8c211da1680f5d9add8170674f27b1f71c34f74e402e2fb5066ebc276f",
        "worktree_digest": "sha256:79349cfd0a1a7f1d697ad349d62fea94e9fbb3ff414f64559d5091718874dfa3",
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
        "head_digest": "sha256:4a4e4e0376947f4fb27dc3426b58ff0af26aaa39af3c37e0b31987d16ca36174",
        "index_digest": "sha256:4a4e4e0376947f4fb27dc3426b58ff0af26aaa39af3c37e0b31987d16ca36174",
        "worktree_digest": "sha256:6f7e52c9673224ee557628ce7efb5604b0d0c842127ea03594504fce085ab084",
        "untracked_digest": "absent"
      },
      {
        "path": "src/p_tick.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:f568f78575253daf94b95f11cbe4a69273ca1143c705bb38213d05fadc52f5df",
        "index_digest": "sha256:f568f78575253daf94b95f11cbe4a69273ca1143c705bb38213d05fadc52f5df",
        "worktree_digest": "sha256:7615519d1c25007c3c7dc7641db7396128d2a26f38bb9d76b23c584f8e939ebe",
        "untracked_digest": "absent"
      },
      {
        "path": "src/render_workers.h",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "clean",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:9b0aa6542d68090524cb6aca5ac4ea17c7b8e92b22d51f931f1e4b311bee4569",
        "index_digest": "sha256:9b0aa6542d68090524cb6aca5ac4ea17c7b8e92b22d51f931f1e4b311bee4569",
        "worktree_digest": "sha256:9b0aa6542d68090524cb6aca5ac4ea17c7b8e92b22d51f931f1e4b311bee4569",
        "untracked_digest": "absent"
      },
      {
        "path": "src/sv_main.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:26b9cc911d593be5547f4aa329a1dd7f79de21e4fa1373ecf83c3c79ad1f223f",
        "index_digest": "sha256:26b9cc911d593be5547f4aa329a1dd7f79de21e4fa1373ecf83c3c79ad1f223f",
        "worktree_digest": "sha256:0a2fad5e4e720936be42f51c42fc3ea901a260ee4f045e64f23cf6a730fdbb91",
        "untracked_digest": "absent"
      },
      {
        "path": "src/version.h",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:31903b8bd19771cf2a542dc968595532d213e154267ce69a12daf175d27f3b41",
        "index_digest": "sha256:31903b8bd19771cf2a542dc968595532d213e154267ce69a12daf175d27f3b41",
        "worktree_digest": "sha256:59c7e0b5b1d04ca133b58bdb2b5fbcbcc0665e5dec561f0b4fb7c66ffd395977",
        "untracked_digest": "absent"
      },
      {
        "path": "src/w_wad.h",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:a92e0dd687675ddffc7bd80e4f220be3a9c29e1137e228697645d7e944eb93bd",
        "index_digest": "sha256:a92e0dd687675ddffc7bd80e4f220be3a9c29e1137e228697645d7e944eb93bd",
        "worktree_digest": "sha256:5179359dc93abae01eef74e565eceb465b70d4016df334d2fd47138b002a25f5",
        "untracked_digest": "absent"
      },
      {
        "path": "src/win32/i_main.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:bf7180ffc88255bfd2cf27615db3244c70711a06f17f2841192ba31c7dcd8351",
        "index_digest": "sha256:bf7180ffc88255bfd2cf27615db3244c70711a06f17f2841192ba31c7dcd8351",
        "worktree_digest": "sha256:2a35948124d5c49c962bb1f14d17df66aa31d22afc3cd8c7e5bbd6329a9ce0d9",
        "untracked_digest": "absent"
      },
      {
        "path": "tools/benchmark-actors.py",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "clean",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:4822cf887c7ac7aca9c42d5562032e720f3ffdc26f93f111418df243ea139dea",
        "index_digest": "sha256:4822cf887c7ac7aca9c42d5562032e720f3ffdc26f93f111418df243ea139dea",
        "worktree_digest": "sha256:4822cf887c7ac7aca9c42d5562032e720f3ffdc26f93f111418df243ea139dea",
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
    "D_DoomLoop",
    "D_Display",
    "TickThinkers",
    "network_ExecuteOutput",
    "RenderWorkers"
  ],
  "related_symbols": [
    "RunThinkers",
    "G_Ticker",
    "P_CheckPosition",
    "P_CheckSight",
    "atterm"
  ],
  "execution_path": [
    "D_DoomMain -> D_DoomLoop: initialize capture once, poll snapshots outside measured loop",
    "G_Ticker -> P_Ticker -> RunThinkers -> TickThinkers -> virtual Tick; preserve all guards and order",
    "D_Display -> Renderer::RenderView; scoped view excludes display presentation",
    "RenderWorkers::Run -> Consume on owner and workers; scope batch and owner join wait separately",
    "NETWORK_LaunchPacket -> ordered worker or synchronous network_ExecuteOutput",
    "atterm registered at loop entry closes session before earlier engine teardown"
  ],
  "pdg_constraints": [
    "PDG file-level controls returned 12 of 247 edges, not a complete slice; source lines 550-604 verifies Tick guards and lifetime",
    "Do not access node after Tick for class identification; resolve and copy sampled class name before Tick",
    "No profiler lock held across engine calls, worker dispatch, waits, or disk writes",
    "Stop must not wait for active scopes because stop can run nested within a measured main-loop scope"
  ],
  "architectural_patterns": [
    "New independent header core with RAII scopes and generation gate; new engine bridge cpp",
    "Mutex-protected bounded aggregates, thread identifiers, log2 latency histograms; snapshots copy under lock then serialize outside lock",
    "No game RNG usage; TLS sampling PRNG; inclusive overlapping wall time clearly marked",
    "Owner-only lifecycle and file IO; worker scopes only publish measurements; cap thread/class records and report overflow"
  ],
  "files_to_modify": [
    "src/d_main.cpp",
    "src/dthinker.cpp",
    "src/g_game.cpp",
    "src/p_map.cpp",
    "src/p_sight.cpp",
    "src/network.cpp",
    "src/render_workers.h",
    "src/CMakeLists.txt",
    "src/play_profile.h",
    "src/play_profile.cpp",
    "docs/play-session-profiling.md",
    "tools/analyze-play-profile.py"
  ],
  "tests": [
    "Isolated INI runtime captures: start/stop/restart, normal exit, partial-file analysis, map/renderer metadata",
    "Profiler-on/off deterministic actor benchmark and overhead comparison where repeatable",
    "Standalone core concurrency/generation/bounds checks as profiler validation"
  ],
  "verification_commands": [
    "powershell -NoProfile -ExecutionPolicy Bypass -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
    "python tools/benchmark-actors.py --help",
    "python tools/analyze-play-profile.py <session.jsonl>"
  ],
  "risks": [
    "Graph callers incomplete for virtual/template/function-pointer calls; source and compiler are authoritative",
    "Profiling perturbs timings; sample estimates and inclusive overlap cannot prove speedups",
    "Normal shutdown saves final capture; forced termination retains only flushed checkpoints",
    "Owner checkpoint IO may cause a hitch; measure and report its duration"
  ],
  "assumptions": [
    "D_DoomLoop is common client/server entry, verified in source",
    "User permits normal profiler validation under existing testing authorization; preserve user INI",
    "Existing January compatibility is unchanged"
  ],
  "open_questions": [],
  "avoid": [
    "Do not optimize engine behavior in this change",
    "Do not change protocol/version/worker defaults or actor ordering",
    "Do not overwrite user INI",
    "Do not report GPU timing or stack coverage that is not captured"
  ]
}
```

## 12. Assumptions and deferred work
[assumed] Instrumented scopes will identify useful subsystems; external CPU stack/GPU profiling can follow if unknown time dominates. No optimization or speedup is promised. Abnormal termination cannot guarantee final save; checkpoints retain partial data.

## 13. Definition of done
Launch and console capture works for client/server; named profile is analyzable; Windows x64 build/package updated; measured limits documented; January compatibility and user configuration preserved; changes pushed.
