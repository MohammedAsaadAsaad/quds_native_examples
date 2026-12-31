# quds_engine

A modular, reusable 2D & systems game engine package written **100% in Native Quds** (zero C code inside the engine package).

## Modules

- `quds_engine` (`src/lib.quds`): Window lifecycle, fixed-timestep microsecond clock, continuous keyboard/mouse input, bilingual Arabic/English HUD helpers, and optional subsystem facades.
- `quds_engine/math2d`: `@noalloc` 2D vectors, rectangles, deterministic fast PRNG, color interpolation, and trigonometric helpers.
- `quds_engine/renderer`: `@noalloc` pure-Quds software ARGB32 framebuffer renderer supporting gradients, alpha blending, additive bloom/radial glow, shockwave rings, laser beams, filled triangle rasterization, and parallax grids.
- `quds_engine/physics`: `@noalloc` circle-circle, AABB, circle-AABB, and ray-segment vs. circle collision primitives.
- `quds_engine/camera`: `Camera2D` with smooth target tracking and trauma-based screen shake.
- `quds_engine/particles`: Pre-reserved zero-churn particle pool (sparks, additive glow embers, expanding shockwaves).
- `quds_engine/pathfinding`: A* grid pathfinding and Dijkstra flow fields (automatically stripped by tree shaking if unused).
- `quds_engine/proj3d`: 3D vector/matrix math and perspective wireframe projection (automatically stripped by tree shaking if unused).
- `quds_engine/audio_synth`: Procedural PCM waveform and explosion synthesizer (automatically stripped by tree shaking if unused).
