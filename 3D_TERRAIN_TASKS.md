# 3D Map and Synthetic Terrain Tasks

## Goal and scope

Explore a genuine 3D map using artificial land elevations while preserving the
existing 2D renderer, its appearance, and its performance optimizations.

**Status:** Stages 1-7 are implemented and locally validated. The optional
experimental viewport renders synthetic relief clipped to land contours, with separate sea
and inland-water surfaces, with orthographic/perspective navigation and triangle
picking. Navy water uses FFT waves confined to the sea and inland-water
meshes, with static water as a fallback. Stages 8-10 have not started.
Verification of the enabled build on Qt 6.9 MSVC/NMAKE CI remains pending.

Recommended route: an optional **Qt Quick 3D `View3D`** with C++ custom geometry.
The first milestone is terrain, water, lighting, and camera controls. Roads,
buildings, labels, and live data follow only after that milestone is verified.

Not in the initial scope:

- Real elevation datasets or claims of geographic height accuracy.
- Physically simulated water, reflections, shadows, or post-processing.
- Replacing the existing 2D renderer.
- Rewriting map parsing, services, or application workflows.

## Existing code to reuse

| Component | Reuse and limitation |
| --- | --- |
| [Layer geometry](hmiios2014/layerGeometry.h) | Reuse map vertices, rings, and indices. Existing vertex Z is not terrain elevation. |
| [Layer parser](hmiios2014/layerParser.cpp) | Retain coordinate conversion and layer parsing; layer-depth metadata must remain separate from height. |
| [Coordinate transforms](hmiios2014/geoTransform.h) | Reuse centered, metre-based map coordinates. |
| [Polygon tessellation](hmiios2014/polygonTessellator.cpp) | Reuse contour/hole semantics, but boundary triangulation alone cannot create interior hills. |
| [Current renderer](hmiios2014/SceneGraphMapRenderer.cpp) | Preserve retained geometry, palette behavior, and text caching in 2D mode. |
| [Scene-graph geometry](hmiios2014/SceneGraphGeometry.cpp) | Existing Point2D layouts are not a terrain mesh format. |
| [Map integration](hmiios2014/TSDWindow.cpp) | Retain services and layer visibility; camera projection and picking need a separate 3D path. |
| [Application presentation](hmiios2014/hmiios2014.cpp) | The native QQuickView can host the optional 3D viewport and existing QML controls. |
| [Water shader](hmiios2014/shaders/water.frag) | Reuse noise mathematics and navy styling, not the complete screen-space QSG material. |

## 1. Establish the 2D baseline

- [x] Record Release performance at a fixed resolution, device pixel ratio,
  backend, MSAA setting, and Vsync setting.
- [x] Cover wide view, zoomed labels, all static layers, and animated water.
- [x] Record frame-time distributions and distinguish map-render throughput
  from full-application/presented FPS.
- [x] Run the relevant existing rendering regressions.
- [x] Capture representative 2D images for later comparisons.

**Checkpoint:** a reproducible baseline exists. The previously observed 120 FPS
in some views is not treated as a guarantee for all views or for 3D.

### Recorded baseline

The existing full-map benchmark now reports p50/p95/p99 updatePaintNode times
and frameSwapped intervals. An optional `--baseline-output` directory saves
raw sample distributions, metadata, and one PNG per view. Output failures
stop the benchmark instead of silently omitting artifacts.

Local Release measurements: Qt 6.12.0 / MinGW, OpenGL, basic render loop,
1280 x 768 logical pixels, device pixel ratio 2 (2560 x 1536 physical pixels),
requested 4x MSAA, update idle delay 0, and a 120 Hz monitor. The initial scene
contained 1,000,284 scene-graph vertices. Auto Swing was enabled.

| View | Vsync requested | Renders/s | Update p50/p95/p99 (ms) | Swap interval p50/p95/p99 (ms) |
| --- | --- | --- | --- | --- |
| Wide | No | 161.4 | 0.287 / 0.341 / 0.361 | 6.089 / 7.177 / 10.204 |
| Zoomed/labels | No | 120.0 | 1.192 / 3.397 / 3.657 | 8.095 / 10.659 / 13.092 |
| Water | No | 183.5 | 0.265 / 0.311 / 0.333 | 5.370 / 6.101 / 9.930 |
| Wide | Yes | 120.0 | 0.290 / 0.429 / 0.575 | 8.318 / 11.680 / 14.017 |
| Zoomed/labels | Yes | 118.4 | 1.274 / 3.481 / 3.858 | 8.207 / 10.942 / 13.078 |
| Water | Yes | 119.6 | 0.285 / 0.335 / 0.378 | 8.354 / 9.479 / 14.478 |

These are map-render throughput and CPU timings, not GPU timings,
full-application/live-data FPS, or proof of physically displayed frames.
Tail intervals exceed the 8.33 ms budget in several views. Images are
representative captures, not deterministic golden images: camera swing,
water time, and HUD values can change between runs.

Local outputs are retained in the ignored build directory:

- [Uncapped measurements](build/baselines/stage-1/map-baseline-uncapped.json)
- [Vsync measurements](build/baselines/stage-1/map-baseline-vsync.json)
- [Wide view](build/baselines/stage-1/wide-vsync.png)
- [Zoomed labels](build/baselines/stage-1/zoomed-labels-vsync.png)
- [Animated water](build/baselines/stage-1/water-vsync.png)

To regenerate from the repository root, in a Qt-configured PowerShell shell:

```powershell
cmake -S . -B build\performance -DCMAKE_BUILD_TYPE=Release -DHMIIOS_ENABLE_3D_TERRAIN=OFF
cmake --build build\performance --config Release --target flightTrailRenderTests polygonTessellationTests qmlBootstrapTests
ctest --test-dir build\performance -C Release --output-on-failure -R "^(polygonTessellationTests|sceneGraphWaterRenderTests|waterEffectRenderTests|buildingRenderTests|minorRoadRenderTests|fullMapRenderTests|fullMapVsyncRenderTests|qmlBootstrapTests)$"
$env:QSG_RHI_BACKEND = "opengl"
$env:QT_QPA_UPDATE_IDLE_TIME = "0"
Push-Location hmiios2014
..\build\performance\bin\flightTrailRenderTests.exe --full-map --baseline-output ..\build\baselines\stage-1
..\build\performance\bin\flightTrailRenderTests.exe --full-map-vsync --baseline-output ..\build\baselines\stage-1
Pop-Location
```

Use the configuration-specific executable directory with multi-config
generators. Reconfigure CMake before recording so its build-revision metadata
is refreshed. Run benchmarks without concurrent builds or other rendering
tests. The existing missing aeroways DBF warning remains unrelated.

## 2. Add an isolated, optional 3D viewport

- [x] Introduce a build feature for Qt Quick 3D, with explicit dependency checks.
- [x] Keep CMake and qmake feature selection consistent.
- [x] Require Quick 3D only when that feature is enabled; report
  missing dependencies explicitly.
- [x] Verify deployment scans include the 3D runtime only for enabled builds,
  excluding incidental QML debugging plugins.
- [x] Add a runtime 2D/3D selection only in builds with 3D support.
- [x] Start with View3D's default Offscreen render mode for correctness.
- [x] Render a simple test mesh with a camera and directional light before
  integrating map data.
- [x] Verify the local Qt configuration in Release and Debug.
- [ ] Verify the enabled feature on Qt 6.9 MSVC/NMAKE CI.

**Checkpoint:** the optional viewport renders successfully, and builds without
3D support retain the existing behavior and dependencies.

### Implemented viewport and verification

- CMake option: `HMIIOS_ENABLE_3D_TERRAIN`; default is ON. Experimental
  synthetic terrain must not be presented as measured Singapore terrain.
- qmake enables terrain by default; use `CONFIG+=no_terrain3d` to disable it.
- The terrain resource is included in default builds and excluded when terrain
  support is disabled. Main.qml lazily loads the scene only after the 3D button
  is selected.
- The test scene uses a perspective camera, directional light, green ground
  plane and cube, and a navy background. Stage 4 replaces that test geometry
  with terrain; 3D map layers remain unimplemented.
- The 2D renderer is hidden and its animation paused in 3D mode. Switching back
  unloads the preview and resumes the same map without changing its settings.
- Loading errors are logged, shown in the status bar, and restore 2D.
- Existing qmlBootstrapTests checks the inactive default. The optional
  terrainPreviewRenderTests checks actual OpenGL rendering, camera changes,
  resizing, repeated switching, unchanged 2D viewport pixels, and error recovery.

Verified locally:

| Check | Result |
| --- | --- |
| CMake Release/Debug, feature OFF and ON | Application and bootstrap targets built |
| qmake Release/Debug, feature absent and enabled | Application compiled and linked |
| Default Release regression selection | 8 tests passed |
| Enabled Release/Debug bootstrap and preview | 2 tests passed per configuration |
| Default Debug bootstrap | Passed |
| Windows production deployment dry runs | No Quick 3D entries by default; 3D runtime included when enabled |
| Qt 6.9 MSVC/NMAKE CI | Pending; no local MSVC compiler or Qt 6.9 kit |

See [README](README.md#optional-3d-test-viewport) for enablement and deployment
commands. [Rendered test scene](build/terrain3d/terrain-preview.png) is retained
locally. Its navy background is not an implementation of 3D water.

Qt Quick 3D's [GPLv3/commercial licensing](https://doc.qt.io/archives/qt-6.9/qtquick3d-index.html#licenses-and-attributions)
must be considered before distributing an enabled build. No project licensing
changes are made by this implementation.

## 3. Define synthetic terrain data and coordinates

- [x] Use a dedicated terrain representation with positions, normals, optional
  UVs, indices, and accurate bounds.
- [x] Adopt a documented world convention:
  `(worldX, worldY, worldZ) = (mapX, elevation, -mapY)`.
- [x] Use one world unit per metre and retain the current local map origin.
- [x] Keep layer order separate from physical elevation and depth bias.
- [x] Define a deterministic height function from seeded smooth noise and
  several broad hills or ridges.
- [x] Start with nominal heights of 0-150 metres and optional 3-5x vertical
  exaggeration; label these values as synthetic.
- [x] Provide canonical grid sampling for stage 4 mesh generation, sharing the
  same height definition as arbitrary-point sampling.
- [x] Reject invalid dimensions, non-finite coordinates, and invalid indices
  with explicit errors.

**Checkpoint:** the same inputs produce the same terrain; coordinates align
with the existing map, and heights are not confused with layer depth.

### Implemented terrain model and verification

[SyntheticTerrain](hmiios2014/SyntheticTerrain.h) and its
[implementation](hmiios2014/SyntheticTerrain.cpp) provide CPU-only data and
sampling, independent of Quick 3D:

- `TerrainParameters` defaults to a 50 km square centered on the local origin,
  a 129 x 129 grid, seed 1, maximum nominal elevation 150 m, and exaggeration 1.
  These are synthetic defaults, not measurements of Singapore's terrain.
- `elevationAt(mapX, mapY)` combines three seeded smooth value-noise scales
  with three broad hills. Heights are bounded by zero and the configured
  maximum; changing the grid resolution does not change the height field.
  Sampling uses neither time nor global random state.
- `worldPositionAt` maps local metre coordinates to
  `(mapX, nominalElevation * verticalExaggeration, -mapY)`.
  `gridWorldPosition` delegates to that sampler, including exact rectangle
  endpoints. `mapPosition` converts world X/Z back to map X/Y.
  World positions use float precision, matching existing map vertices.
- Exaggeration does not change nominal heights. A positive finite value such
  as 3-5 can emphasize the relief; it is not capped at 5.
- `TerrainMesh` owns world positions, unit normals, 32-bit triangle indices,
  and optional UVs, with const buffer/bounds accessors. Bounds cover indexed
  geometry only, excluding unused vertices.
- Invalid parameters, non-finite data, incomplete/degenerate triangles,
  mismatched UVs, and indices outside the vertex buffer throw explicit
  exceptions. Bounds and grid spacing are validated for float world precision;
  spacing must exceed the largest float step at the bounds to prevent
  adjacent samples collapsing.
- Application sources remain behind the CMake/qmake 3D feature gate.
  The standalone [CPU tests](tests/syntheticTerrainTests.cpp) require only
  Qt Core/Gui and run with Quick 3D disabled.

Verified locally with Qt 6.12.0 / MinGW:

| Check | Result |
| --- | --- |
| Default Release CPU terrain tests and QML bootstrap | Passed |
| Enabled Release application, CPU tests, preview and bootstrap | Built; 3 tests passed |
| Enabled Debug application, CPU tests, preview and bootstrap | Built; 3 tests passed |
| Enabled qmake Release/Debug application | Compiled and linked |
| Qt 6.9 MSVC/NMAKE CI | Still pending |

The CPU regressions cover repeatability, seed variation, bounded relief,
height/slope continuity across noise boundaries, resolution-independent
sampling, exaggeration, map/world coordinates, indexed bounds, and malformed
inputs. Run them from a configured build:

```powershell
cmake --build build\performance --config Release --target syntheticTerrainTests
ctest --test-dir build\performance -C Release --output-on-failure -R "^syntheticTerrainTests$"
```

**Stage boundary:** stage 3 supplies data and sampling. Stage 4 below adds mesh
generation, normals and GPU rendering using `gridWorldPosition`.
Coastline tapering and land/water coverage remain stage 5.

## 4. Generate a cached indexed terrain mesh

- [x] Start with a 129 x 129 grid: 16,641 vertices and 32,768 triangles before
  coastline processing.
- [x] Generate interior vertices; do not merely lift coastline vertices.
- [x] Compute normals after applying vertical exaggeration.
- [x] Set correct triangle winding and geometry bounds.
- [x] Fit the initial camera and clipping planes to metre-based terrain bounds;
  full camera controls are implemented in stage 6 below.
- [x] Upload geometry through QQuick3DGeometry and retain it across frames.
- [x] Separate CPU mesh generation from render-resource updates; synchronize
  immutable data without accessing GUI-owned state from the render thread.
- [x] Regenerate only when terrain inputs change, not when the camera moves.
- [x] Evaluate a 257 x 257 grid only after measuring the initial mesh.

The larger grid has 66,049 vertices and 131,072 triangles. It requires 32-bit
indices or subdivision into smaller meshes. With 32 bytes per vertex and
32-bit triangle indices, raw buffers total approximately 3.5 MiB, excluding
coastline processing, textures, and other resources.

**Checkpoint:** wireframe and lit views show genuine interior relief, correct
normals, and no repeated terrain-buffer uploads during camera motion.

### Implemented cached mesh and verification

- `SyntheticTerrain::generateMesh()` samples every interior and boundary grid
  vertex through the canonical sampler, generates normalized UVs and two
  upward-facing counter-clockwise triangles per cell, and computes smooth
  normals from exaggerated world-space differences. Edges use one-sided
  differences; double-precision cross products and normalization avoid
  intermediate float overflow/underflow.
- [TerrainGeometry](hmiios2014/TerrainGeometry.cpp) exposes the validated CPU
  snapshot through QQuick3DGeometry. Position, normal and UV attributes use a
  32-byte stride; indices always use U32, including the 257 x 257 grid.
  Actual indexed bounds are supplied to Qt.
- Initial generation waits for QML component completion, batching initial
  parameter assignments. Changed seed, resolution or exaggeration rebuild
  once; equal assignments do nothing. Camera motion, resizing and wireframe
  toggling leave the snapshot and submitted buffers unchanged.
- Pure CPU generation is separate from geometry submission. The GUI thread
  constructs an immutable snapshot and owned QByteArray copies; Qt performs
  render-thread synchronization and resource retention. No custom render-thread
  code reads GUI state. Generation is currently synchronous, not an asynchronous
  worker. The preview caps resolution at 257 to bound this prototype's workload.
- The preview replaces the cube/plane with green terrain at 5x exaggeration.
  A bounding-sphere camera fit accounts for perspective field of view and
  viewport aspect ratio, with near/far planes derived from the same bounds.
  A Wireframe checkbox exposes the actual triangle grid.
- Generation errors are logged and surfaced through the preview, including
  initial component failures; the main interface restores 2D. Failed CPU
  generation leaves the previous snapshot and buffers untouched.
- A new preview instance generates once on entry; switching back unloads its
  resources as in stage 2. There is no global cross-instance terrain cache.

Local Qt 6.12.0 / MinGW Release measurements, median of five CPU generations,
recorded first for the initial grid and then for the larger grid:

| Grid | Vertices | Triangles | Raw buffer bytes | CPU generation median |
| --- | --- | --- | --- | --- |
| 129 x 129 | 16,641 | 32,768 | 925,728 (0.88 MiB) | 1.53 ms |
| 257 x 257 | 66,049 | 131,072 | 3,686,432 (3.52 MiB) | 6.61 ms |

These timings include CPU mesh validation, but exclude buffer packing, GPU
upload and rendering. Raw sizes exclude additional CPU/Qt/GPU copies and
render-target allocations. They do not establish 3D FPS or legacy performance
parity. The default remains 129 x 129.

Verified locally:

| Check | Result |
| --- | --- |
| Default Release application, CPU tests and QML bootstrap | Built; 2 tests passed |
| Enabled Release/Debug application, CPU tests, preview and bootstrap | Built; 3 tests passed per configuration |
| Enabled qmake Release/Debug application | Compiled and linked |
| OpenGL basic and threaded render loops | Preview checks passed |
| Qt 6.9 MSVC/NMAKE CI | Still pending |

Regressions verify interior samples, all vertices referenced, triangle winding,
edge/flat-grid normals, exaggerated normals, exact packed attributes and U32
indices, actual bounds, camera-frustum containment including portrait resize,
visible wireframe changes, cached buffers during camera motion, changed/equal
inputs, larger-grid rendering, and error recovery. The qmake build retains
pre-existing member-initialization-order warnings in the application constructor.

```powershell
cmake --build build\terrain3d --config Release --target syntheticTerrainTests qmlBootstrapTests HMIIOS
ctest --test-dir build\terrain3d -C Release --output-on-failure -R "^(syntheticTerrainTests|terrainPreviewRenderTests|qmlBootstrapTests)$"
$env:QT_FORCE_STDERR_LOGGING = "1"
.\build\terrain3d\bin\syntheticTerrainTests.exe --mesh-benchmark
```

[Current terrain preview](build/terrain3d/terrain-preview.png) is retained locally
and now shows stage 5's clipped fixture rather than the original stage 4 square.
The grid counts/timings above describe the unmasked stage 4 generator.
User camera controls are documented in stage 6 below.

## 5. Preserve coastline and inland-water coverage

- [x] Respect the existing land contours, islands, and hole semantics.
- [x] Taper synthetic elevations toward zero at shorelines.
- [x] For the first visual prototype, use an explicitly approximate land mask
  or boundary treatment.
- [x] Inspect small islands, narrow channels, and inland-water holes.
- [x] Before claiming coastline parity, clip boundary cells or use an
  appropriate constrained triangulation strategy.
- [x] Do not treat triangle-centroid filtering as exact coastline clipping.
- [x] Ensure inland water and terrain share compatible elevations; a sea-level
  plane alone is not sufficient for lakes inside elevated terrain.
- [x] Avoid coincident land/water surfaces and visible gaps.

**Checkpoint:** the prototype's coastline limitations are documented. Accurate
coverage is a separate gate before replacing any existing map presentation.

### Implemented coverage and verification

[CoastalTerrain](hmiios2014/CoastalTerrain.cpp) uses immutable snapshots from the
existing [TSDWindow](hmiios2014/TSDWindow.cpp), including reclaimed/man-made land.
It retains OddEven hole semantics and derives a padded metre-based domain from
the land bounds. Sea and land cutouts reuse identical contour rings as OddEven
complements, avoiding repeated Boolean subtraction of the shared shoreline.
An earlier subtraction-based prototype lost approximately 6.7% of the bundled
domain; the shared-ring implementation passes the coverage checks below.

Grid strips/cells are intersected with the land polygons and triangulated with
the existing GLU tessellator. Boundary triangles gain an interior sample so
sub-grid islands can carry relief. This is polygon clipping, not centroid
filtering. The shoreline-adjusted height field blends nearby boundary levels
over a nominal 1 km influence; normals use the exaggerated field. Sea is flat
at zero. Each inland region has a flat level from its lowest synthetic boundary
sample, with coastal-connected regions at zero and hole/island semantics retained.
The Water Area setting toggles lake meshes and land holes together.

[TerrainGeometry](hmiios2014/TerrainGeometry.cpp) now generates on Qt Concurrent
workers. Inputs are immutable, cancellations are checked during generation,
revisions coalesce to the newest request, and unloading never exposes scene
objects to workers. Land, sea and inland-water buffers are packed together
before GUI-thread submission. Failed input/generation reports an error and
restores 2D; retained snapshots survive failed generation. Camera/resize/
wireframe changes keep geometry cached.

Verified locally with Qt 6.12 / MinGW:

| Check | Result |
| --- | --- |
| Default Release application, CPU coverage/terrain and bootstrap | Built; 4 selected tests passed |
| Enabled Release/Debug application, CPU coverage/terrain, preview and bootstrap | Built; 5 selected tests passed per configuration |
| Enabled qmake Release/Debug application | Compiled and linked |
| Basic/threaded OpenGL preview | Passed at the time; the water-visibility check was later found insufficient and replaced in stage 7 |
| Bundled-map 129 x 129 land mesh | 131,112 vertices; 206,792 triangles |
| Bundled-map CPU clipping/generation | Approximately 2.2 seconds in Release; not an FPS measurement |
| Bundled-map inland-water regions | 570; one zero-area float-precision fragment reported and omitted |
| Projected domain coverage error | Approximately 0.000006%; required relative error below 0.001% |
| Sampled footprint partition | No gaps/overlaps at 1,024 sample points |
| Qt 6.9 MSVC/NMAKE CI | Pending |

The [CPU tests](tests/coastalTerrainTests.cpp) measure coverage independently
of the grid tessellation, retain a 20 m island, coastal/lake holes and elevated
lake islands, check local water levels, reject malformed snapshots and validate
Water Area OFF. [Preview tests](tests/qmlBootstrapTests.cpp) additionally check
buffer retention, rapid input coalescing against the latest CPU result, water
buffer clearing/recreation, unload during work and invalid-input recovery.

```powershell
cmake --build build\terrain3d --target HMIIOS coastalTerrainTests syntheticTerrainTests qmlBootstrapTests
ctest --test-dir build\terrain3d --output-on-failure -R "^(coastalTerrainTests|coastalTerrainMapTests|syntheticTerrainTests|terrainPreviewRenderTests|qmlBootstrapTests)$"
```

**Limitations:** heights and water levels are artificial; the shoreline taper is
an approximate visual treatment. Float coordinates and QPainterPath/GLU clipping
can collapse tiny fragments and do not establish exact coastline parity or
watertight 3D topology. Coverage metrics cannot prove every narrow channel or
absence of all local cracks. The refreshed preview is a controlled fixture;
the bundled dataset is separately CPU-validated. Stage 7 shading and stage 6
camera controls are documented below.

## 6. Add camera controls and terrain picking

- [x] Start with a tilted orthographic camera for a readable map-style view.
- [x] Add perspective mode using the same mesh.
- [x] Support orbit, pan, zoom, reset, and reasonable pitch/distance limits.
- [x] Choose near/far clipping planes that limit depth precision problems.
- [x] Replace inverse-2D coordinate lookup with ray-to-terrain picking.
- [x] Convert picked world positions back through the existing map transforms.
- [x] Preserve 2D camera state when entering or leaving 3D mode.
- [x] Verify resizing, high-DPI coordinates, and fullscreen transitions.

**Checkpoint:** controls are stable, picked locations match visible terrain,
and switching modes does not corrupt existing navigation.

### Implemented camera controls and picking

[TerrainPreview](hmiios2014/qml3d/TerrainPreview.qml) now defaults to the
40-degree tilted orthographic view. Perspective uses the same scene/meshes
and keeps the current orbit/pan/zoom state. Full-scene bounds include sea and
inland water, not just land. Magnification, mapping and input use View3D's
logical canvas dimensions, with device-pixel conversion handled by Qt.
Controls reserve space below the render canvas.

| Input | Action |
| --- | --- |
| Left drag; arrow keys | Orbit |
| Right/middle drag, Shift + left drag; Shift + arrows | Pan |
| Wheel/trackpad; `+` / `-` | Zoom |
| Perspective checkbox; `P` | Change projection |
| Reset button, double-click; `R` | Reset camera |
| Left click | Pick a surface and report geographic coordinates/nominal height |

Keys work while the canvas has focus; unhandled fullscreen keys propagate to
the existing main window. Orbit pitch is bounded to 30-80 degrees, above the
perspective horizon at the viewport's top edge. Zoom scale is 0.10-4, with a
minimum camera distance of 0.25 scene radii. Ground-plane pan is bounded to
two scene radii and clamps drag coordinates to the canvas. Camera-plane ray
origins, independent of clipping, prevent panning from becoming stuck when
the target plane lies before clipNear. Near/far planes follow projected scene
depth and include a scene-scale minimum near distance.

[TerrainMesh::intersectRay](hmiios2014/SyntheticTerrain.cpp) performs double-
precision ray/triangle intersection with an indexed-bounds rejection,
front-face culling, shared-edge tolerance and maximum-distance clipping.
[TerrainGeometry::pickRay](hmiios2014/TerrainGeometry.cpp) selects the nearest
rendered land/sea/inland-water hit and converts `(worldX, -worldZ)` through the
existing [geographic helpers](hmiios2014/geoTransform.h). The map origin and
exaggeration belong to the published snapshot, including during a rebuild.
It picks the rendered triangles, not a bounding-box proxy or noise height.
The status bar reports misses/errors or longitude, latitude and nominal
synthetic elevation. Picking runs on clicks rather than every hover frame.

Verified locally on Qt 6.12 / MinGW:

| Check | Result |
| --- | --- |
| Default Release application and selected CPU/bootstrap tests | Built; 4 tests passed |
| Enabled Release/Debug application and selected CPU/render/bootstrap tests | Built; 6 tests passed per configuration |
| Enabled qmake Release/Debug application | Compiled and linked |
| Both projections / portrait and landscape resize / fullscreen restore | Passed |
| Native high DPI and `QT_SCALE_FACTOR=2` | Logical-pixel pan and projected picking passed |
| Mouse orbit/right-drag/click, wheel and keyboard reset | Passed |
| Camera/pan/zoom bounds and recovery from pan limit | Passed |
| Geometry retention and hidden 2D input/settings isolation | Passed |
| Real-map indexed land-ray query | Approximately 1.5 ms for 206,792 triangles in one Release run |
| Basic/threaded OpenGL preview | Passed locally |
| Qt 6.9 MSVC/NMAKE CI | Pending |

CPU regressions cover nearest-hit selection despite triangle order, tilted
faces, shared edges, bounding-box false positives, back faces, parallel rays,
finite clipping distances and malformed rays, including 100 km coordinate
offsets. Preview tests project a known rendered triangle and recover its
position within 0.2 m, then round-trip geographic transforms within 0.01 m.
They check pan motion within 0.5 logical pixels, all surface bounds in the
reset frustum using both matrix checks and Qt's actual viewport projection,
unchanged buffers during navigation/projection/fullscreen,
and isolation from the retained 2D viewport.

```powershell
cmake --build build\terrain3d --target HMIIOS syntheticTerrainTests coastalTerrainTests qmlBootstrapTests
ctest --test-dir build\terrain3d --output-on-failure -R "^(syntheticTerrainTests|coastalTerrainTests|coastalTerrainMapTests|terrainPreviewRenderTests|terrainPreviewHiDpiRenderTests|qmlBootstrapTests)$"
```

**Limitations:** picking uses the current float mesh, not a real elevation
dataset. Its linear triangle scan is suitable for prototype click queries;
continuous hover or much larger meshes would need acceleration. Timings do
not certify FPS, GPU performance or other hardware/backends. Camera state is
local to the lazy 3D preview and resets after unloading; the separate 2D
camera/settings are retained.

## 7. Adapt the navy water appearance to 3D

- [x] Begin with a flat sea plane at elevation zero.
- [x] Use world-space surface coordinates so the pattern follows the sea rather
  than sticking to the screen.
- [x] Adapt the existing deterministic noise to animated surface normals and
  subtle navy highlights in a Quick 3D material.
- [x] Preserve continuous motion without per-frame random flicker.
- [x] Keep inland-water visibility synchronized with existing layer controls.
- [x] Test opacity explicitly and retain correct 2D water behavior.
- [x] Defer vertex displacement, reflections, and more expensive effects until
  the basic scene meets its performance goals.

**Checkpoint:** camera motion does not make the water texture slide across the
screen, and the 2D water shader remains unchanged.

### Implemented 3D water and verification

The earlier shader-based stage described below has since been replaced by the
FFT water implementation documented in the README. The following notes describe
the historical stage, not the current implementation.
The 2D water shader remains unchanged.

- The sea mesh remains a flat zero-elevation surface; inland water stays on the
  separate synchronized geometry produced by `CoastalTerrain`.
- Sea and inland-water `Model`s are scene nodes, not children of the geometry
  object. They share animated time while using separate `CustomMaterial`s.
- The former terrain-water fragment shader sampled world X/Z
  through `VAR_WORLD_POSITION` and adapts the 2D shader's deterministic,
  quintic-interpolated value noise to animated normals and navy highlights.
  Derivative-based filtering reduces aliasing when zoomed out. A 120-second
  circular drift loops continuously without per-frame random seeds.
- Sea and inland opacity are explicit properties (`0.92` and `0.78` by default)
  with alpha blending, and remain independent. The existing `256` inland-water
  display-mask check controls geometry creation and the material's visibility.
- The existing [2D water fragment shader](hmiios2014/shaders/water.frag) is
  unchanged. Stage 7 adds no vertex displacement, reflection, shadow, or
  post-processing path.
- The previous check only verified QML properties and could pass when the
  water models did not render. The new OpenGL tests compare actual pixels:
  water coverage, visible real-time motion, still/loop-seam stability,
  independent sea and inland alpha at 0, 0.5 and 1, and world-locked panning.
  They also toggle inland water through the existing display mask. The same
  pixel checks run on the bundled map when shapelib is available.

Verified locally:

| Check | Result |
| --- | --- |
| Enabled Release/Debug CMake application and three 3D render tests | Built; passed |
| Enabled qmake Release/Debug application | Built |
| Default Release application, 2D water and bootstrap tests | Built; 4 tests passed |
| CPU terrain and bundled coastline tests | 3 tests passed |
| Qt 6.9 MSVC/NMAKE and other graphics backends | Not verified |

These are correctness checks, not 3D frame-rate or GPU-cost measurements.

## 8. Introduce vector layers incrementally

Add one layer family at a time and measure its incremental cost.

- [ ] Drape roads as triangle ribbons, subdividing long segments before height
  sampling so they do not cut through hills.
- [ ] Use small, documented surface offsets rather than layer-order numbers
  as physical heights.
- [ ] Extrude building footprints using stable synthetic feature heights.
- [ ] Define how buildings meet sloped ground without floating foundations.
- [ ] Batch buildings and roads by layer/tile rather than creating one QML
  Model for every feature.
- [ ] Add terrain-anchored station and vehicle markers.
- [ ] Project label anchors into a cached screen-space overlay; hide anchors
  behind the camera and address terrain/building occlusion separately.
- [ ] Derive road-label angles from projected road segments.
- [ ] Preserve layer toggles, palette alpha, and existing service ownership.

**Checkpoint:** each enabled layer aligns with terrain, has predictable
visibility, and has a measured rendering cost.

### Stage 8 progress: roads

Main roads, minor roads and motorways use one asynchronously generated indexed
ribbon mesh per layer, reusing the existing layer snapshots, palette alpha and
visibility bits. Road geometry samples the actual rendered land and water
triangles, subdivides source segments to at most 50 m, and uses a 2 m vertical
offset. Pieces whose corners cannot be sampled are skipped and reported. The
offset and subdivision are approximations, not a guarantee against intersection
with steep terrain. Meshes are retained across camera changes and visibility
toggles; source or terrain changes trigger cancellable regeneration.

CPU and rendered-pixel tests cover terrain alignment, uncovered pieces, layer
visibility and alpha, retained geometry and snapshot replacement, including the
bundled map. One local Release run generated main roads in 337 ms (75,574 source
vertices, 194,140 triangles), minor roads in 1,533 ms (248,103 source vertices,
587,756 triangles), and motorways in 179 ms (44,205 source vertices, 87,748
triangles), with no uncovered pieces in these datasets. These single-run
wall-clock generation times are not GPU, frame-time or FPS measurements.
Buildings, other markers, labels and layer-by-layer rendering measurements remain
outstanding.

Railways use the same draped-line pipeline, visibility bit and palette color.
Live flights use enlarged aircraft models oriented by reported track or recent
movement. Batched, fading trails retain up to 90 recorded positions and
barometric altitudes; they update through the existing service while 2D is
hidden. Marker centres and trail points are kept at least 100 m above the
rendered surface; out-of-coverage positions are hidden and break trails. Flight
labels, station and vehicle markers, and rendering-cost measurements remain
outstanding.

## 9. Verify performance and rendering correctness

- [ ] Measure terrain-only, terrain-plus-water, roads, buildings, labels, and
  full-application/live-data scenarios separately.
- [ ] Record CPU/GPU timing, presented FPS, draw calls, geometry memory, and
  repeated uploads using suitable profiling tools.
- [ ] Compare identical camera paths and display settings.
- [ ] Treat 120 FPS / 8.33 ms per frame as a target on the reference machine,
  not an established result; report median and tail frame times.
- [ ] Investigate bottlenecks before adding tile culling or distance-based
  detail. Keep shadows and post-processing disabled initially.
- [ ] If offscreen composition is significant, evaluate View3D render modes
  only with visual checks for depth, clipping, transparency, and QML overlays.
- [ ] Recheck the unchanged 2D mode against the baseline and investigate
  regressions beyond normal run-to-run variation.

**Checkpoint:** the observed performance envelope and any unmet targets are
reported explicitly; Vsync-capped averages alone do not certify success.

## 10. Add focused tests and complete build validation

- [ ] Add CPU tests for deterministic terrain, coordinate conversion,
  shoreline behavior, normals, bounds, and picking.
- [ ] Add hardware-backed 3D rendering tests for relief, depth occlusion,
  camera projection, coastline coverage, and mode switching.
- [ ] Keep optional 3D tests separate from existing 2D-only targets.
- [ ] Distinguish unavailable hardware backends from genuine rendering failures.
- [ ] Re-run relevant existing tests, including polygonTessellationTests,
  sceneGraphWaterRenderTests, waterEffectRenderTests, buildingRenderTests,
  minorRoadRenderTests, and the applicable full-map benchmarks.
- [ ] Preserve [polygonTessellationTests.cpp](tests/polygonTessellationTests.cpp);
  change it only if shared 2D behavior needs new regression coverage.
- [ ] Validate Release/Debug CMake builds and qmake builds with 3D both enabled
  and disabled, including the Qt 6.9 MSVC/NMAKE CI path.
- [ ] Update build/deployment instructions and document synthetic heights,
  supported features, limitations, and measured performance.

**Checkpoint:** the feature is reproducible, optional, tested, and documented,
with no unverified claims of legacy performance parity.

## Milestones and decision gates

1. **Baseline and optional viewport:** Steps 1-2.
2. **First terrain demo:** Steps 3-6; lit hills, coastline, water coverage, and
   working camera/picking. Review before adding more layers.
3. **Water and map detail:** Steps 7-8, with a performance check after each layer.
4. **Validated optional 3D mode:** Steps 9-10.

If measured Quick 3D overhead prevents the target workload from meeting its
budget after focused optimization, reassess a custom QQuickRhiItem renderer.
Do not maintain two new 3D engines before evidence justifies that investment.

## Official Qt references

- [View3D and render modes](https://doc.qt.io/archives/qt-6.9/qml-qtquick3d-view3d.html)
- [Custom geometry example](https://doc.qt.io/archives/qt-6.9/qtquick3d-customgeometry-example.html)
- [QQuick3DGeometry](https://doc.qt.io/archives/qt-6.9/qquick3dgeometry.html)
- [QQuickRhiItem alternative](https://doc.qt.io/archives/qt-6.9/qquickrhiitem.html)
