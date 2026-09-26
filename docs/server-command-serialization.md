# Server command encoding assessment

The existing packet compression/transmission worker remains enabled by default. Command encoding and client-buffer bookkeeping remain on the server owner thread.

The explicit `-mtbench +mt_bench_profile 1` instrumentation now records generated command construction separately. It wraps `BuildNetCommand` using the generator, not edits to generated files. Timing ends before dispatch to clients. Outside that benchmark, only the inactive scope check executes; no clock calls run.

An official January client joined Oku MAP01. Both runs activated all 23,241 living monsters (`missing=0`). Across 175 ticks, each encoded 848,128 generated commands. Serial packet output measured 45.092 ms total encoding; threaded packet output measured 45.472 ms. That is about 0.26 ms/tick, including clock overhead, or about 0.6% of the profiled thinker time. This measures generated commands emitted inside thinker execution, not every server command or every server subsystem. It is not an end-to-end networking speedup claim.

Source and graph inspection: `SERVERCOMMANDS_MoveThing` checks/reuses live position state, captures values, encodes the actor NetID, sends, then updates last-position bookkeeping. Other generated command fields include live actor/name/string data. `NetCommand::sendCommandToClients` filters current clients and writes ordered buffers through `SERVER_CheckClientBuffer`, which may flush packets. Moving the whole path to a worker would require immutable snapshots plus drains at every ordering boundary. Sending each tiny command as a separate job is unlikely to recoup the capture/dispatch overhead; this is an engineering inference from the measured cost, not a measured worker comparison.

No second serialization worker is enabled or claimed. The plan's safety/performance gate rejects speculative concurrency here. The high-value wire-byte compression/transmission path is preserved. Collision and rendering improvements address larger measured costs.

Reproduce with `tools/benchmark-monsters.py --profile` and the same server, official January client, IWAD and Oku WAD arguments used by the normal monster benchmark. Raw evidence: [server-command-profile.json](benchmarks/server-command-profile.json).
