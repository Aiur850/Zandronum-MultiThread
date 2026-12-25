# Distant SND15 view in Vulkan

A 23.48-second client profile at 1920x1080 averaged 81.9 FPS. Each frame
took 12.21 ms on average, including 10.61 ms in display and 9.20 ms in the
3D view. These are nested wall times. ACS took about 0.03 ms per frame.
The capture had no camera coordinates or GPU timestamps.

## Reproduction

The fixed camera was reconstructed from a screenshot at approximately
X -49, Y 6426, eye Z 9818, yaw 351.24 degrees, pitch 0.92 degrees,
FOV 90 degrees. The test loaded Lexicon build 133 SND15 with the Nexus Infinity Gods mod stack,
no monsters, dynamic lights on, uncapped FPS, VSync off and FMOD running
with the process muted. This single-player reproduction still had items
in the scene. It approximates a cleared multiplayer map.

A preliminary sweep gave 85 FPS at 1920x1080 and 84 at 1024x576. Turning
around gave 267 FPS. Disabling lights for diagnosis gave 135 FPS in the
original direction. This suggested that geometry and lighting work per
view mattered more than pixel count on this machine.

## What changed

* Vulkan tests the actual four corners of ordinary walls against the
  current view. It skips draw passes only when every corner is safely
  outside the same side plane. Walls retain their sort positions. Split
  edges, sky hacks, translucent lists, attached decals and camera textures
  keep their existing paths. Unverified vertex projections disable the test.
* For light passes on triangles and quads, Vulkan tests the same sloped
  floor or ceiling vertices that the draw loop uses. The sector, its light
  list and neighbouring surfaces keep their original visibility rules.
* Ordinary Vulkan wall fans submit four vertices together. Glow, split
  edges and colour gradients use per-vertex submission.
* The shared hardware renderer skips empty decal and light work and reads
  per-surface timers only for `stat rendertimes` or `bench`.

The engine still builds and sorts the scene. Its existing BSP clipper
rejects some areas behind solid walls. The new test makes no assumptions
about geometry hidden by bars, ledges, sprites or other occluders.

## Measurements

Comparing `ce6a193` and this change on a Ryzen 9 7950X and RTX 4090,
two fixed-camera runs per build yielded 1,706 timed frames per build after
excluding 180 initial and six trailing camera samples per run. FPS is
total frames divided by elapsed time. The diagnostic builds recorded the
same camera and phase timings. No camera override ships in the game.

| Vulkan at 1920x1080 | Before | After |
| --- | ---: | ---: |
| FPS | 83.78 | 104.05 |
| Mean frame, ms | 11.94 | 9.61 |
| 95th percentile frame, ms | 15.86 | 13.38 |
| 3D view, ms | 9.47 | 7.29 |
| Wall light checks per frame | 2,684 | 378 |
| Floor and ceiling light checks per frame | 7,078 | 4,126 |

Two synchronized captures, the fixed view and a rotated view with
additive lights, matched the original RGB pixels at 1920x1080. The
rotated test also checked 850,602 sorted items against serial sorting.
One OpenGL run per build gave 92.76 and 92.66 FPS, within run variation.
The software renderer, simulation and network protocol are unchanged.

Two separate Vulkan checks used the normal executables and the built-in
frame benchmark. In one 20-second SND15 multiplayer replay segment, FPS
rose from 156.7 to 164.3 while the 95th percentile frame time changed
little (15.99 to 15.90 ms). The starting view of unmodified Doom II
MAP01 changed by about 1% over eight seconds. Neither single comparison
establishes a repeatable gain for other scenes or other hardware.
