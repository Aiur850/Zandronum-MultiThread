# Optional multipass light preparation

`gl_threaded_lights` defaults to **false**. Enable with `gl_threaded_lights 1` together with `r_threaded_render 1` to evaluate other workloads. It does not alter the shader lighting path.

The owner snapshots light values and plane/vertex geometry, then workers calculate colors, projection vectors, rejection and UV coordinates. Workers receive no actor pointers, CVARs or GL context. The owner joins before issuing GL calls in the original order. Even rejected wall quads retain the original blend/color state updates. Thread-local owner scratch storage is reused only after each join; there are no callbacks in the batch helpers.

The 768-light generated test includes normal, additive and subtractive lights. At 1920x1080, four paired 1,200-frame runs measured initial medians of 1.34525 ms serial and 1.36505 ms threaded (1.5% slower). Reusing buffers and increasing task size did not reverse the regression: medians 1.34430 vs 1.38400 ms (3.0% slower). These are complete RenderView times for a synthetic scene, not gameplay FPS estimates. The default therefore retains the original serial path.

Validation compared 307,200 live light preparations against the original setup and wall-UV calculations. A separate 20,000-input fixture (11,990 accepted lights) checks exact geometry, color, scale and rejection across visibility, radius, desaturation, side, additive and subtractive cases. ASan/UBSan and TSan passed on the isolated CPU calculations. Runtime validation is opt-in through `r_render_validate 1`.

Raw runs: [light-worker-results.json](benchmarks/light-worker-results.json). Generate the workload with `python tools/make-light-workload.py build/tests/lights.wad` and the CPU fixture with `python tools/make-light-reference-test.py`.
