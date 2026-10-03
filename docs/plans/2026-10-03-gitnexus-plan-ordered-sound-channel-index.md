# Ordered sound-channel index plan

Evidence pinned at 6809250b49c4f452ef0067979c8bdecd4e04bb97. Deep planning follows the user's standing preference. Typed GitNexus schema-4 runner and index receipts are current; generic tool staleness prose points at another checkout. Source verification governs semantics.

## 1. Objective
Reduce sound bookkeeping in the user's full-mod SF227 workload without changing sound order, actor behavior, save format or wire protocol.

## 2. Current Behaviour
[verified] Global newest-first Channels is scanned for actor queries and sound limits (src/s_sound.cpp:1070-1118,1466-1521,1726-1894). Actor destruction also scans unrelated channels. Previous runtime samples attribute most game-thread stacks to these routines (docs/sf227-sound-crash.md).

## 3. Relevant Architecture
[verified] Allocation/return prepends to global/free lists (src/s_sound.cpp:618-677). Start initializes IDs/source after renderer allocation (1172-1194); load initializes via archive (2476-2480). Relink and stop mutate actor association (1726-1757,2347-2370). Save serialization names fields explicitly, so transient links can remain absent from the archive (2392-2423). FMOD UpdateSounds invokes System::update; callbacks call S_ChannelEnded (src/sound/fmodsound.cpp:2440-2450,2621-2644). Commented callback thread assumptions require runtime confirmation.

## 4. GitNexus Findings
[graph] impact S_StartSound upstream: HIGH, sound wrappers and CCMD flows. S_GetChannel HIGH: StartSound/SerializeSounds; S_ReturnChannel CRITICAL: Init/StopChannel/ChannelEnded/RestoreEvictedChannel; S_StopChannel CRITICAL: eviction, shutdown, relink, start and stop variants. FSoundChan CRITICAL layout reach. CheckSingular HIGH: StartSound and RestartSound. UNKNOWN results for several cpp definitions were resolved with source searches showing actor destruction, ACS, savegame and renderer callers; they are not treated as safe zeros.

## 5. Statement-Level PDG Findings
[graph] pdg_query controls S_IsChannelUsed anchored its one-line prototype at line 110 and returned no edges. No usable statement-level conclusion. [verified] Source requires newest-first first-match results, unchanged seen-mask updates, limit early exits and CHAN_EVICTED filtering. Relinking must not reorder the global list.

## 6. Proposed Changes
Add hash-keyed intrusive ordered subsequences for actor, resolved SoundID and original OrgID. Each FSoundChan receives transient links and a creation ordinal. Ordinary insertion is at the head; rekeying inserts by original ordinal. Preserve global Channels unchanged. Register zero-initialized allocated channels, remove before mutation/free, reinsert after start/load/relink, and update null-actor membership on stop. Narrow actor query/start/relink loops and sound-limit scans; singular existence uses OrgID index. [inferred] This removes unrelated-channel work while retaining predicate order. No AActor layout change is needed. If remaining samples show eviction-heavy sound scans, restrict the SoundID index to non-evicted channels with complete flag-transition hooks and differential checks.

## 7. Implementation Sequence
1. Add ordered index and randomized oracle tests; implement lifecycle hooks and narrowed loops as one coherent change.
2. Build with diagnostic thread checks and indexed-versus-global subsequence checks. Exercise sound-enabled full mods, shutdown, restart, relink and save/load.
3. Measure baseline/candidate sound-enabled workloads sequentially. Investigate remaining sound bottlenecks within this scope. Keep only supported changes.
4. Refresh graph, review diff, commit master, build both x64 executables, compatibility check, package and push.

## 8. Test Strategy
Use actual index implementation in native randomized lifecycle tests. Check null keys, rehashing, reuse, interleaved relinking, order, duplicate channels, eviction filtering and limit early exit. Instrument game lookup helpers to compare complete indexed subsequences against original Channels and detect non-owner-thread access. Run full-mod SF227 with sound at copied 1920x1080 settings, plus small save/load and sound restart fixtures. Compile through existing tools/build-windows-cpp26.ps1 and compare runtime profiles. No claim of auditory equivalence from timing alone.

## 9. Risk and Impact Analysis
CRITICAL lifecycle hooks can leave dangling entries unless every mutation removes old membership first. All direct callers listed in section 4 must remain valid, including zero initialization and partially initialized renderer channels. Pointer-to-pointer bucket heads require reference-stable map storage. Reentrancy must not retain map iterators across renderer calls. The union-only stop-all-actor function remains unchanged to preserve its existing predicate. No concurrency is introduced.

## 10. Files Expected to Change
src/s_sound.cpp, src/s_sound.h, new src/sound/s_channelindex.h, test/benchmark tools and results documentation. Temporary diagnostic instrumentation can be generated separately and must not slow release builds.

## 11. Reusable Implementation Context
```json
{
  "implementation_context": {
    "task_summary": "Preserve sound behavior while eliminating unrelated-channel scans",
    "evidence_provenance": {
      "schema_version": 2,
      "head_commit": "6809250b49c4f452ef0067979c8bdecd4e04bb97",
      "generated_plan_path": "docs/plans/2026-10-03-gitnexus-plan-ordered-sound-channel-index.md",
      "global_dirty_digest": {
        "algorithm": "sha256",
        "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
        "value": "0a9c85780067d9afcd0764f307b60891e3cee927ee11eaeb5ec7826d10fd82cd"
      },
      "cited_path_manifest": [
        {
          "path": "docs/sf227-sound-crash.md",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:f23fd755af5a45281ec38dcb4060436baa2fffb593bdde6bc2040e3400cef445",
          "index_digest": "sha256:f23fd755af5a45281ec38dcb4060436baa2fffb593bdde6bc2040e3400cef445",
          "worktree_digest": "sha256:f23fd755af5a45281ec38dcb4060436baa2fffb593bdde6bc2040e3400cef445",
          "untracked_digest": "absent"
        },
        {
          "path": "src/s_sound.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:c5fdfdbcb99b98e96d6896c6601e00e509a3ee24d33bcd22eefb318f75d8fc49",
          "index_digest": "sha256:c5fdfdbcb99b98e96d6896c6601e00e509a3ee24d33bcd22eefb318f75d8fc49",
          "worktree_digest": "sha256:4069370c9b822226d71d56631766099e7324980bc0722145b664565c1c6be2d3",
          "untracked_digest": "absent"
        },
        {
          "path": "src/s_sound.h",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:16f71cb648a210424d3939e9f1efb5238e0eca4ae9637b0175ea0108ae0c6a15",
          "index_digest": "sha256:16f71cb648a210424d3939e9f1efb5238e0eca4ae9637b0175ea0108ae0c6a15",
          "worktree_digest": "sha256:fb4954f17adcd738dcc9c4a52e59af24e36db459cccb93c6279c8b6f3b469d8a",
          "untracked_digest": "absent"
        },
        {
          "path": "src/sound/fmodsound.cpp",
          "object_kind": {
            "head": "regular",
            "index": "regular",
            "worktree": "regular",
            "untracked": "absent"
          },
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:535b4219714399898e52dd527da7366ff40cbe1bbf3be8ce2c7f5c7f7a0dceb6",
          "index_digest": "sha256:535b4219714399898e52dd527da7366ff40cbe1bbf3be8ce2c7f5c7f7a0dceb6",
          "worktree_digest": "sha256:656f56ba0991a9b82f1a339f81b833dc3998258739ed57a0dc5259822773710d",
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
          "state": "clean",
          "rename_from": null,
          "rename_to": null,
          "head_digest": "sha256:4568a0edf0648d6f8cde016c85c5842f7c81494077d64387c0eac566eda68402",
          "index_digest": "sha256:4568a0edf0648d6f8cde016c85c5842f7c81494077d64387c0eac566eda68402",
          "worktree_digest": "sha256:d016bd82b6648ed6b05bf80d4ac901360eb871b18fcf767b7404eb8770d6be5a",
          "untracked_digest": "absent"
        }
      ]
    },
    "acceptance_criteria": [
      "Exact global subsequence order",
      "Lifecycle and runtime differential checks pass",
      "Sound-enabled SF227 measurable improvement",
      "x64 normal/profile builds and January compatibility",
      "Commit/push master"
    ],
    "primary_symbols": [
      {
        "symbol": "S_StartSound",
        "file": "src/s_sound.cpp",
        "role": "indexed lookup or lifecycle"
      },
      {
        "symbol": "S_RelinkSound",
        "file": "src/s_sound.cpp",
        "role": "indexed lookup or lifecycle"
      },
      {
        "symbol": "S_IsChannelUsed",
        "file": "src/s_sound.cpp",
        "role": "indexed lookup or lifecycle"
      },
      {
        "symbol": "S_ReturnChannel",
        "file": "src/s_sound.cpp",
        "role": "indexed lookup or lifecycle"
      },
      {
        "symbol": "S_CheckSoundLimit",
        "file": "src/s_sound.cpp",
        "role": "indexed lookup or lifecycle"
      }
    ],
    "related_symbols": [
      {
        "symbol": "S_GetChannel",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_SerializeSounds",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_StopChannel",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_CheckSingular",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_IsActorPlayingSomething",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_StopSound",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_ChangeSoundVolume",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_GetSoundPlayingInfo",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_ChannelEnded",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_RestartSound",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      },
      {
        "symbol": "S_EvictAllChannels",
        "relationship": "lifecycle/query",
        "relevance": "preserve existing behavior"
      }
    ],
    "execution_path": [
      "Actor action -> sound start/query",
      "Sound channel allocation and source initialization",
      "FMOD update -> channel callback -> return or eviction",
      "Actor destruction -> relink/detach/stop"
    ],
    "pdg_constraints": [],
    "architectural_patterns": [
      {
        "pattern": "intrusive linked lists with pointer-to-pointer previous link",
        "example_location": "src/s_sound.cpp:S_LinkChannel",
        "usage_guidance": "Keep global list intact; add ordered subsequences"
      }
    ],
    "files_to_modify": [
      {
        "file": "src/s_sound.h",
        "symbols": [],
        "intended_change": "Transient channel links/order"
      },
      {
        "file": "src/s_sound.cpp",
        "symbols": [],
        "intended_change": "Ordered actor and sound indices with lifecycle hooks"
      },
      {
        "file": "src/sound/s_channelindex.h",
        "symbols": [],
        "intended_change": "Ordered index implementation"
      },
      {
        "file": "tools/test-sound-channel-index.cpp",
        "symbols": [],
        "intended_change": "Lifecycle differential and timing tests"
      },
      {
        "file": "tools/benchmark-sound-channels.py",
        "symbols": [],
        "intended_change": "Sound-enabled fixture and report"
      },
      {
        "file": "docs/sound-channel-index.md",
        "symbols": [],
        "intended_change": "Measured results and limitations"
      }
    ],
    "tests": [
      {
        "file": "tools/test-sound-channel-index.cpp",
        "scenarios": [
          "empty and null keys",
          "random add/remove/rekey with global oracle",
          "oldest/newest/interleaved relinking",
          "channel reuse and large lists",
          "same-channel duplicate first match",
          "evicted filtering and limit early exit"
        ]
      }
    ],
    "verification_commands": [
      "clang-cl /O2 /std:c++latest /EHsc tools/test-sound-channel-index.cpp",
      "powershell -File C:/Codex/CPP26-Toolchain/build-multithread.ps1",
      "python build/event-delivery-smoke.py"
    ],
    "risks": [
      "CRITICAL Get/Return/Stop/channel layout lifecycle reach",
      "HIGH StartSound and CheckSingular",
      "FMOD callback thread ownership and reentrancy",
      "First-match and limit-count ordering"
    ],
    "assumptions": [
      "Validate callbacks and queries share thread at runtime before final delivery",
      "Actor and sound ID mutations confined to inspected lifecycle paths; confirm by compiler and runtime oracle"
    ],
    "open_questions": [
      "Whether active-only sound index is necessary after actor lookup improvement; implement only with measured evidence and flag-transition hooks"
    ],
    "avoid": [
      "No mod edits",
      "No new audio threads",
      "No sound cap or throttling",
      "No protocol or savegame field changes",
      "Do not optimize union-only StopAllSoundsFromActor as if it checked SourceType"
    ]
  }
}
```

## 12. Assumptions and Open Questions
Runtime callback ownership remains a validation gate. Full-mod timing varies with audio completion and actor evolution; use repeated fixed-work comparisons, report scope and dispersion. Active-only indexing is conditional on measurements. No guarantee of an absolute fastest implementation or universal smoothness is possible.

## 13. Definition of Done
Ordered/lifecycle differential checks pass, sound-enabled measurements improve, delivered x64 normal/profile builds retain January compatibility, graph gates are complete, changes committed and pushed to master, remaining bottlenecks disclosed.
