# Qt Widgets to QML Migration Tasks

Estimated effort: **8–14 weeks** for one full-time developer, assuming functional parity and no major visual redesign. The estimate assumes the existing C++ domain logic is retained and the map renderer remains C++.

## 1. Define the GUI and business-logic boundary — 2–4 weeks

- [x] Inventory responsibilities currently owned by `hmiios2014` and `TSDWindow`.
- [x] Define Widgets-independent C++ service APIs for bus routes, bus-stop tracking, arrivals, and flight tracking.
- [x] Define a QML-bindable C++ view model for map display and operation state.
- [x] Define `AppConfigService` for configuration values, field updates, and persistence.
- [x] Extract bus route and arrival worker orchestration and state from `TSDWindow` into a Widgets-independent `BusInfoService`.
- [x] Extract flight polling and tracking-table state from `TSDWindow` into a Widgets-independent `FlightTrackingService`.
- [x] Move configuration storage, field access, load, and save operations out of the Widgets main window.
- [x] Keep QMainWindow geometry, translation, and camera/config synchronization in `hmiios2014` as the Widgets presentation adapter; domain services remain independent of Widgets.
- [x] Move map display, effect, and operation state out of `TSDWindow` into `MapViewModel`.
- [x] Keep OpenGL rendering and map input handling in the dedicated `OpenglWindow`/`TSDWindow` renderer component, communicating state through services and `MapViewModel`.
- [x] Keep the bus and flight services and map view model independent of Qt Widgets and QML types.
- [x] Add focused tests for configuration service persistence/updates, bus route state, flight tracking-table state, and map view-model state.
- [x] Add focused tests for all extracted business/application state in this stage.

## 2. Set up the Qt Quick application — 1–2 weeks

- [x] Add the Qt Quick and QML modules to the CMake application target.
- [x] Create a resource-based QML bootstrap and load it from `main`, retaining the Widgets UI as the visible interface until Stage 3.
- [x] Expose the C++ services/view models as QML context properties; keep them owned by the main window, which outlives the QML engine.
- [x] Confirm QML resource loading and engine startup/shutdown with a headless smoke test; build and run the available MSYS2/UCRT64 test configuration.

## 3. Rebuild the application interface in QML — 2–4 weeks

- [x] Recreate the main window layout, menus, toolbars, and status/FPS display.
- [x] Recreate fullscreen, normal-window, map-centering, display-layer, rendering-effect, and vsync controls.
- [x] Rebuild the map-layer filter and synchronize checkbox states with the C++ display mask.
- [x] Rebuild bus-route and bus-stop input flows, including account-key prompting and validation.
- [x] Rebuild the bus-arrival display and its show, update, and clear behavior.
- [x] Preserve language switching and translations.
- [x] Preserve configuration persistence for window state, camera state, display mask, and user options.

## 4. Integrate the C++ map renderer — 2–4 weeks

- [x] Replace the standalone map surface with a `QQuickItem` that contributes map geometry to the Qt Quick scene graph.
- [x] Connect the QML host to the renderer, services, and view-model camera/layer/rendering controls.
- [x] Forward mouse, wheel, and numeric-key input to the renderer and use the Quick item size for rendering.
- [ ] Verify scene-graph resource lifecycle, resizing/high-DPI behavior, and vsync behavior with Qt Quick.
- [ ] Check rendering performance and visual parity with large map datasets and live overlays.
- [x] Rewrite map-layer geometry drawing to use Qt Quick scene-graph geometry/material nodes instead of OpenGL VBO drawing.

> The map item now builds cached per-layer scene-graph geometry nodes. GLU tessellates polygon contours with odd-even winding (equivalent to fan-triangle parity away from rasterization boundaries); `Substract` layers combine all rings before fill, while `Fill` layers accumulate per-ring fills. Large meshes are split at primitive boundaries to fit Qt's 16-bit batch indices. The Shader Toys toggle enables animated ocean and inland-water shading. Exact legacy stencil and translucent overlap behavior, performance, and full visual parity are not yet certified. Vsync changes request a swap interval on the Qt Quick view, but the graphics backend, driver, or compositor may override the request. When enabled, map updates wait for the view's swap signal. The displayed render FPS measures map renders, not frames physically displayed.

> Building outlines now use cached indexed 2D nodes with a uniform-color material instead of duplicated colored edge endpoints. The bundled dataset reduces geometry-buffer bytes by about 46%; `buildingRenderTests` checks original/compact raster parity and measures retained rendering at two zoom levels. This does not certify full-application FPS parity with the legacy renderer.

> Minor-road lines use cached indexed nodes with correctly premultiplied colors, so palette alpha now controls their opacity. Their bundled geometry-buffer bytes decrease by about 44%; `minorRoadRenderTests` verifies indexed/unindexed raster parity, `roadAlphaRenderTests` checks intensity and zero-alpha transparency, and the renderer integration test checks the actual building/minor-road display bits.

> All map/overlay vertex colors now use one `qPremultiply` conversion, removing per-layer alpha exceptions. Palette alpha works for lines, fills, outlines and points; indexed uniform-color nodes use Qt's flat-color material. Text/rectangles retain native Qt color handling, and procedural water shading is unchanged. Road alpha tests cover minor roads, motorways and main roads; `sceneGraphAlphaRenderTests` checks map and overlay primitives. Previously overbright translucent layers intentionally become dimmer.

> Frame scheduling now defaults Qt's update idle delay to zero while respecting explicit environment overrides. Overlay text nodes/layouts are reused between frames. Full-map Release benchmarks reached the 120 Hz cap in wide and water-effect views; heavily labeled zoomed views remain below that cap, so full legacy performance parity is still open.

> Map feature and MRT station labels are centered above their anchors using cached alignment metrics. Road labels follow map rotation and remain upright, including initially horizontal segments. HUD and live vehicle label placement is unchanged.

> If the renderer must be rewritten to use Qt Quick's scene graph rather than integrated as a C++ component, budget **an additional 3–6 weeks**.

## 5. Validate and complete migration — 1–2 weeks

- [ ] Run existing tests and add regression coverage for migrated UI-to-service workflows.
- [ ] Verify persistence, translations, bus/flight updates, and error handling.
- [ ] Test resizing, high-DPI displays, fullscreen transitions, and supported platforms.
- [ ] Remove obsolete Widgets UI files and dependencies once their replacements are verified.
- [ ] Update build instructions and user-facing documentation.

## Completion criteria

- QML owns the application presentation; C++ services own application workflows and business state.
- Business logic can be tested without constructing Widgets or a QML view.
- The map renderer remains a separately defined C++ component, unless a scene-graph rewrite is explicitly chosen.
- Existing user-visible behavior and configuration are preserved, and the project builds and passes its tests.
