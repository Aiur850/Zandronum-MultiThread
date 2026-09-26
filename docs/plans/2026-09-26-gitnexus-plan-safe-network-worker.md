# GitNexus Engineering Plan

> Task: Introduce measured, safe client/server concurrency in the separate MultiThread repository.
> Evidence verified at commit 4c26e2b99971624a057e4aa4f494c348b1602bb0; fresh GitNexus 1.6.12 index with --pdg.
> Evidence provenance schema 2; exact manifest and dirty digest are included in section 11.

## 1. Objective

Build a usable Windows x64 C++26 foundation for concurrency while retaining January Zan 3.3 compatibility. Implement only concurrency with explicit ownership and measurable validation.

## 2. Current Behaviour

[verified] src/dthinker.cpp:408-480 iterates existing and freshly spawned thinkers, invokes PostBeginPlay and Tick, and checks GC between ticks. Client prediction excludes the local player actor from this loop.
[verified] src/network.cpp:867-973 synchronously compresses each outgoing packet, calls sendto, then updates engine statistics. CVARs, shared scratch memory, and Zstandard contexts are accessed in this path.

## 3. Relevant Architecture

[verified] src/huffman/huffcodec.h:38-57 has a mutable BitWriter pointer inside the shared codec. src/huffman/huffcodec.cpp:245-296 decoding uses local traversal state and the initialized tree. The encode writer cannot be shared by simultaneous encoders.
[verified] src/network.cpp:266-291 recreates codec contexts when compression level changes; 824-835 frees them. Work must finish before reconfiguration or teardown.

## 4. GitNexus Findings

[graph] impact(NETWORK_LaunchPacket, src/network.h, upstream, depth 3): CRITICAL, 16 direct callers, 57 total, seven affected process groups. Definitions and declarations resolve separately; implementation-only impact returned UNKNOWN. Source search confirmed additional browser/auth callers.
[graph] context on the header lists callvote CCMD, CLIENTCOMMANDS_Pong, CLIENT_SendServerPacket, SERVER_ConnectionError, SERVER_Destruct, SERVER_SendClientPacket, SERVER_MASTER_HandleVerificationRequest, SERVER_MASTER_SendBanlistReceipt, SERVER_MASTER_SendServerInfo, SERVER_MASTER_Tick, SERVER_RCON_ParseMessage, SERVER_RCON_Print, SERVER_RCON_UpdateInfo, server_rcon_HandleLogin, server_rcon_HandleNewConnection, and packetarchive SendPacket. All retain the same API and FIFO semantics.
[graph] TickThinkers impact: one direct caller (RunThinkers), LOW. This does not establish safety of arbitrary virtual Tick implementations.
[graph] Index process generation reported entry-point/branch caps; absent edges and flows are not proof of isolation. Initial navigation used the parent index while the new index built; load-bearing analysis uses the new repository.

## 5. Statement-Level PDG Findings

[graph] Packet-send PDG anchored at src/network.cpp:922 identifies send failure at 925 and successful-send statistics at 968-972. Its transitive slice is depth-limited; source confirms these branches.
[graph] TickThinkers PDG lookup is ambiguous between declaration/definition; file slice is broad and capped. [verified] Source establishes the spawn, destruction, prediction, and GC guards directly. No concurrency proof is inferred from the PDG.

## 6. Proposed Changes

Add opt-in diagnostics around RunThinkers/TickThinkers and an explicitly requested local benchmark activation command; never activate monsters in ordinary play. Report living/targeted/ticking monster counts and timing.
After baseline measurement, add a reusable bounded FIFO worker with owned jobs, explicit flush/stop, exception propagation, and deterministic serial fallback. Integrate only if the source/lifetime checks remain valid.
In NETWORK_LaunchPacket copy payload and destination, snapshot compression policy and accounting category on the main thread, then optionally enqueue encode/send work. Keep logging and statistics on the main thread through completion records. Use private output storage, one encoder owner, and flush before synchronous fallback, configuration changes, resource destruction, and shutdown. Preserve exact packet codecs and sequence order.
Expose an opt-in toggle and counters; measure before choosing defaults. Keep simulation and renderer mutation on their owning thread. Deeper actor/render parallelism requires separate evidence and measurement after profiling.

## 7. Implementation Sequence

1. Preserve the baseline executable; build the clone with the existing toolchain.
2. Add opt-in benchmark instrumentation, count and activate all living monsters in oku2v31c MAP01, and collect baseline timings.
3. Implement/test the bounded worker independently, including backpressure and failure behavior.
4. Integrate network snapshots, FIFO transmission, main-thread completions, lifetime barriers, and opt-in controls.
5. Compare serial/threaded output bytes and timing; test official January peers in both directions, reconfiguration, reconnects, map changes, GUI, and shutdown.
6. Document measured results, limitations, and usage; graph-review, commit, push, and package a Windows x64 build.

## 8. Test Strategy

New worker unit tests: empty flush; ordered delivery; source storage reuse; queue saturation; repeated stop/start; flush waiting for in-flight work; worker exception without deadlock. Run sanitizer tests where supported and report platform limits.
Runtime: isolated configs, localhost/nonpublic ports, worker off/on, January client/new server and new client/January server. Compare codec output to serial output for raw auth, Huffman, Zstandard, smart fallback, and changing compression level.
Monster benchmark: supplied oku2v31c.wad MAP01, living monsters assigned a valid target and awakened in one controlled activation pass; report any unactivated actors, use identical setup/settings and fixed sampling windows. Separate simulation timing from frame pacing and networking.

## 9. Risk and Impact Analysis

CRITICAL packet API impact is acknowledged before edits. All 16 graph callers and additional source callers share the same copying boundary. Input lifetime, compression context lifetime, console reentrancy, backpressure, packet ordering, and engine shutdown are explicit gates. A worker may reduce main-thread time while increasing latency or CPU use; do not claim overall gains from worker utilization alone.

## 10. Files Expected to Change

src/network.cpp; src/dthinker.cpp; new isolated worker header/tests; benchmark tooling; validation/usage documentation. Build configuration only if required to link portable threading support.

## 11. Reusable Implementation Context

```json
{
  "task_summary": "Safe, measured client/server concurrency with January protocol compatibility",
  "acceptance_criteria": [
    "x64 C++26 build",
    "owned worker inputs and bounded queues",
    "January client/server interoperability",
    "activated monster benchmark with explicit counters"
  ],
  "evidence_provenance": {
    "schema_version": 2,
    "head_commit": "4c26e2b99971624a057e4aa4f494c348b1602bb0",
    "generated_plan_path": "docs/plans/2026-09-26-gitnexus-plan-safe-network-worker.md",
    "global_dirty_digest": {
      "algorithm": "sha256",
      "canonicalization": "gitnexus-evidence-provenance-v2 NUL-framed UTF-8 records",
      "value": "590528020ea925c19fe4740212e6f521e6ad5819997c1c2812b181d4fbd84311"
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
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:f4c1f539b7d3c7b9ae167c17e0c3f06c7e1916209ce5020fe9569b7b5580d70e",
        "index_digest": "sha256:f4c1f539b7d3c7b9ae167c17e0c3f06c7e1916209ce5020fe9569b7b5580d70e",
        "worktree_digest": "sha256:f06dbc577509e9399a79a57b8164f1125d8e383cb6e0e52a7f11c2a6340c22a3",
        "untracked_digest": "absent"
      },
      {
        "path": "src/huffman/huffcodec.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:dedaa01e7a1757b8da0ee8e5a5e4712102b0c035b54327b71bb25c223c23da63",
        "index_digest": "sha256:dedaa01e7a1757b8da0ee8e5a5e4712102b0c035b54327b71bb25c223c23da63",
        "worktree_digest": "sha256:df48fcff1548e6b99764babcea67fc7fcd544fc45f45cf23debc983466188908",
        "untracked_digest": "absent"
      },
      {
        "path": "src/huffman/huffcodec.h",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:4e186358c5bcc27fd0bf050120642620e863298e735dd3237c392e49c1df4221",
        "index_digest": "sha256:4e186358c5bcc27fd0bf050120642620e863298e735dd3237c392e49c1df4221",
        "worktree_digest": "sha256:970c85097b18e77ee02f69a5bb8a4367070b4fb415e5bf9572dc0ae612def05a",
        "untracked_digest": "absent"
      },
      {
        "path": "src/huffman/huffman.cpp",
        "object_kind": {
          "head": "regular",
          "index": "regular",
          "worktree": "regular",
          "untracked": "absent"
        },
        "state": "unstaged",
        "rename_from": null,
        "rename_to": null,
        "head_digest": "sha256:92a3c9535bfb475bb50fdcb3761ca5514cdd34a71f133b9f3fba1194ded3c004",
        "index_digest": "sha256:92a3c9535bfb475bb50fdcb3761ca5514cdd34a71f133b9f3fba1194ded3c004",
        "worktree_digest": "sha256:537feffc89fda08060b2b61ac27976eb7a64a12a6f558deabf7985d038ca7a4e",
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
        "head_digest": "sha256:f788412cc355dab3b7e1437f3a7d4ee61e3eedf5f1fef73e739ffd68fcd0bc9d",
        "index_digest": "sha256:f788412cc355dab3b7e1437f3a7d4ee61e3eedf5f1fef73e739ffd68fcd0bc9d",
        "worktree_digest": "sha256:6f8a5dde2cd2a7a45797a57eaf6dd1f23d06675782be2e08d2a06eb7dc50baff",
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
        "head_digest": "sha256:d853a88de65b514561fffd0d108f685915ba6580813361e20ffd6a6b1d963fdf",
        "index_digest": "sha256:d853a88de65b514561fffd0d108f685915ba6580813361e20ffd6a6b1d963fdf",
        "worktree_digest": "sha256:47994d53b9874250ac938e13c83c5b364a360fc0000b1cf19f8220db39f4d3cd",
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
      "symbol": "NETWORK_LaunchPacket",
      "file": "src/network.cpp",
      "lines": "867-973",
      "role": "snapshot outgoing work"
    },
    {
      "symbol": "TickThinkers",
      "file": "src/dthinker.cpp",
      "lines": "435-480",
      "role": "measure serial simulation"
    }
  ],
  "related_symbols": [
    {
      "symbol": "network_DestructZstd",
      "relationship": "resource lifetime",
      "relevance": "drain before context destruction"
    }
  ],
  "execution_path": [
    "main thread constructs packet",
    "compression",
    "sendto",
    "statistics"
  ],
  "pdg_constraints": [
    {
      "description": "send errors guard statistics",
      "affected_statements": [
        "src/network.cpp:925",
        "src/network.cpp:968"
      ],
      "implementation_consequence": "successful-send accounting only; no console or game state from worker"
    }
  ],
  "architectural_patterns": [
    {
      "pattern": "main-thread simulation ownership",
      "example_location": "src/dthinker.cpp:TickThinkers",
      "usage_guidance": "retain tick/spawn/GC ordering"
    }
  ],
  "files_to_modify": [
    {
      "file": "src/network.cpp",
      "symbols": [
        "NETWORK_LaunchPacket",
        "NETWORK_GetPackets",
        "network_DestructZstd"
      ],
      "intended_change": "optional ordered output worker and counters"
    },
    {
      "file": "src/dthinker.cpp",
      "symbols": [
        "RunThinkers",
        "TickThinkers"
      ],
      "intended_change": "opt-in timing and monster activation diagnostics"
    }
  ],
  "tests": [
    {
      "file": "tests/ordered_worker_test.cpp",
      "scenarios": [
        "FIFO, capacity/backpressure, flush, restart, shutdown, callback failure"
      ]
    }
  ],
  "verification_commands": [
    "tools/build-windows-cpp26.ps1 (x64 developer environment with documented dependency paths)"
  ],
  "risks": [
    "CRITICAL packet API reach",
    "statistics/error callback reentry",
    "codec lifetime and mutable encode writer",
    "overhead can outweigh overlap"
  ],
  "assumptions": [
    "benchmark uses isolated configs and supplied IWAD/PWAD"
  ],
  "open_questions": [
    "Does networking consume enough time to justify default enablement?",
    "Which actor calculations can later be split without changing sequential semantics?"
  ],
  "avoid": [
    "No arbitrary parallel actor Tick calls",
    "No worker access to actor pointers, CVARs, engine logging, or client tables",
    "No new wire opcodes or protocol bumps",
    "No speedup claim without measurements"
  ]
}
```

## 12. Assumptions and Open Questions

[assumed] An isolated benchmark can hold all monsters active without unrelated scripts immediately undoing activation; counters must verify this. The supplied map is not a substitute for mod regression testing.
Network gains and queue overhead are unknown until measured. Arbitrary actor ticks and rendering are not yet proven safe to parallelize. Further optimization choices follow profiling; no massive speedup is promised.

## 13. Definition of Done

Working separate repository and fresh index; implementation with documented ownership/lifetime rules; reproducible benchmark with activation evidence; successful x64 build and January interoperability checks; committed/pushed changes and distributable executable. Clearly identify which work is actually parallel and all unverified functionality. If measurements reject an optimization, retain serial defaults and record that result.
