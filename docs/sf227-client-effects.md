# SF227 client effects

Enable **Options > Display Options > Adaptive particle density** or use
`cl_adaptiveparticles 1` in the client console. The default is off.
`cl_adaptiveparticles 0` restores full density for new effects. For more
headroom use `gl_lights 0` to turn off dynamic lighting. Use
`gl_lights 1` to turn it back on.

## What changes

- With adaptive density on, multiplayer clients and client-demo playback
  keep the first 16 FireSpark, 4 BoulderSmall and 4 FireParticleFloat
  spawns per game tick. They keep one in 16 additional spawns per class.
  This reduces visible debris during heavy bursts. The limits apply
  across all sources of a class on that client. A mod counting local
  effects or reacting to debris impacts may observe fewer of them.
- Only explicit client-only `A_SpawnItemEx` calls from actor states with
  no TID are eligible. The filter checks the class, parent, flags, actions,
  state sequence, timings, replacements, light and sound properties.
  It preserves the initial random bob-phase draw and leaves the original
  chance roll and arguments in place. Server-enforced video defaults
  disable this option. Dedicated servers and single-player games never
  reduce the spawn count.
- At full density, simple local effects can move through empty space
  without a full relink. A grid marks possible line bounds in 16-unit
  cells and occupies at most 512 KiB per level. The code checks live
  actors for potential contacts where clipping applies. Uncertain moves,
  polyobject maps, oversized blockmaps, slopes, 3D floors and sector
  changes use the normal path. The last movement step uses the exact
  endpoint for all actors. Actor actions and contacts still run in order.
- Turning off dynamic lights now also prevents actor state changes
  from recreating the attached lights. Enabling lights invokes the
  existing rebuild callback. No network message, game resource, mod,
  FMOD binary or compatibility version changed.

## Multiplayer client replay

The test used a private client recording of SF227 with 31 Nexus Infinity
Gods files. The player fired, flew through the middle of the arena and
circled the fight. This run peaked at 56,426 thinker updates per tick.
The worst recorded live fight reached roughly 111,000. The live profile
contains timings and cannot reproduce that exact randomized encounter.

The comparison used a Windows x64 release build, Vulkan at 1920 x 1080,
VSync enabled, a 144 FPS cap and FMOD 4.44.64 with active sound effects.
Windows muted the test process. Instrumented copies recorded tick and
frame times. Ticks 300 through 1419 cover 32 seconds of simulation.
Rolling lows count completed frames over full windows starting at each
frame boundary. Measurements exclude loading, startup and one baseline
pass that skipped 40 ticks. Test probes are absent from the shipped build.

| Build and client settings | Mean FPS | Lowest 5 s FPS | Lowest 1 s FPS | Thinker ms/tick |
| --- | ---: | ---: | ---: | ---: |
| cd414f7, lights on, two passes | 57.2 to 61.0 | 31.6 | 21 to 22 | 12.85 to 13.07 |
| Updated, lights on, full density | 58.2 | 29.8 | 21 | 12.99 |
| Updated, lights on, adaptive | 80.0 | 47.4 | 33 | 11.11 |
| cd414f7, lights off | 70.8 | 38.6 | 28 | 12.67 |
| Updated, lights off, full density | 79.6 | 45.6 | 32 | 11.17 |
| Updated, lights off, adaptive | 101.4 | 66.8 | 51 | 9.47 |

Each updated row is a single pass with the final code. In two earlier
passes with the same effect counts, adaptive density gave 79.4 to 80.4 FPS
with lights on and 100.8 to 103.1 FPS with lights off. This is client
performance on one route. Other monster rolls, maps, mods, machines and
servers can change the result substantially. The one-second lows still
fell below 60 FPS.

## Verification

- With adaptive density off, the instrumented candidate and baseline
  matched across all 1,120 measured ticks both in normal playback and
  with one game tick per frame. Checks covered ordered actor positions,
  velocities, health, frame, sprite, alpha and state durations, plus the
  ordered light targets. These comparisons do not cover every actor field.
- Two alternating tests reversed which ticks used the movement changes.
  Eligible effect movement took 5.3% and 6.3% less time, saving about
  0.07 ms per game tick. The tests agreed on all actor and light checksums.
  Whole-game FPS at full detail stayed within normal variation.
- Switching lights off mid-replay reduced attached light updates to zero.
  Turning them back on recreated attachments. Adaptive density reduced
  average updates for the three effect classes from 10,351 to 1,506 per
  tick with lights enabled. Shared player position, angle and health
  samples matched the full-detail replay.
- Run `python tools/test-local-effects.py --asan` with clang-cl in an x64
  Visual Studio environment. The fixture exercises the production grid
  and density policy with test inputs. Other regression fixtures are
  `test-actor-setup.py`, `test-position-candidates.py`,
  `test-line-crossings.py` and `test-visual-updates.py` under `tools/`.
