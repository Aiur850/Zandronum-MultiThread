# Texture upscaling workers

`gl_threaded_texture_resize` defaults to true and also requires `r_threaded_render`. It only changes CPU upscaling when `gl_texture_hqresize` is enabled; the user's current setting is zero. Texture decoding, cache ownership, lookup-table initialization and GPU upload remain on the owner thread.

The existing Scale2x/3x/4x and HQ2x/3x/4x kernels run unchanged over 32-row strips. Two input halo rows preserve neighbor access, including both Scale2x passes of Scale4x. Jobs read immutable input, own temporary output and copy disjoint central rows. The owner joins before freeing input or uploading the result. Both portable alpha-preserving HQ and the Windows SSE2 legacy kernels are covered.

Minimum sizes avoid measured small-image regressions: Scale2x 131,072 input pixels, Scale3x 65,536, Scale4x/HQ 16,384; height must be at least 64. Otherwise the original whole-image kernel runs. During review, the HQ RGB lookup initializer was found to omit its final pure-white entry; the loop now initializes all 16,777,216 entries before any jobs start.

Windows C++26 component checks passed 405 cases across all nine paths; Linux ASan/UBSan and TSan passed 270 portable cases. Cases cover tiny/odd sizes, 32-row boundaries, random colors, white, transparency, input immutability and exact output equality. Tests call the production strip dispatcher and HQ kernels, with ScaleNx extracted from production source.

Four alternating 30-repeat kernel samples at 512x512 measured about 2.1?4.3x speedup depending on mode. Small Scale2x/3x tests regressed, motivating the thresholds. These are isolated upscaling timings, not map-loading times or gameplay FPS. Raw evidence: [texture-worker-results.json](benchmarks/texture-worker-results.json).

Generate/compile the fixture using `tools/make-texture-reference-test.py`, linking the HQ kernel sources. Pass any argument to the executable to collect timings. `tools/test-texture-workers.py` exercises the actual Windows integration with generated 512x512 opaque/alpha PNG textures at 1920x1080; `r_render_validate 1` compares worker output against the serial kernel before upload.
