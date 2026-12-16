# TSDWindow usage and class diagram

`TSDWindow` is the C++ map-rendering backend. It still inherits `QWindow`
through `OpenglWindow`, but it is no longer displayed as a separate native
window. Instead, its OpenGL output is rendered into the Qt Quick framebuffer
and composited with the QML interface by a native `QQuickView` hosted in the
top-level widget window. The view, not `TSDWindow`, presents the result.

```mermaid
classDiagram
    direction TB

    class hmiios2014
    class PresentationWindow
    class QMainWindow
    class AppConfigService
    class QWidget
    class QQuickView
    class QQuickWindow
    class MainQML
    class AppMenuBar
    class ConfigurationDialog
    class TSDMapItem
    class QQuickFramebufferObject
    class QQuickFramebufferObject_Renderer {
        <<QQuickFramebufferObject::Renderer>>
    }
    class TSDFramebufferRenderer
    class OpenglWindow
    class QWindow
    class TSDWindow
    class BusInfoService
    class FlightTrackingService
    class MapViewModel
    class RoadGraph
    class MapLayer
    class BaseMapLayer
    class StaticMapLayer
    class LiveMapLayer
    class LayerParser
    class ShapefileLayerParser
    class BusLayerParser
    class FlightLayerParser

    hmiios2014 --|> PresentationWindow
    PresentationWindow --|> QMainWindow
    PresentationWindow ..> QQuickView : configures presentation
    hmiios2014 *-- AppConfigService : configuration
    hmiios2014 *-- QWidget : window container
    QWidget *-- QQuickView : native child
    QQuickView --|> QQuickWindow
    QQuickView o-- MainQML : loads
    MainQML o-- TSDMapItem : MapRenderer item
    MainQML o-- AppMenuBar
    MainQML o-- ConfigurationDialog
    AppMenuBar ..> hmiios2014 : Vsync control
    ConfigurationDialog ..> AppConfigService : edits fields
    AppConfigService ..> hmiios2014 : configuration observer
    hmiios2014 *-- TSDWindow : creates and deletes

    TSDMapItem --|> QQuickFramebufferObject
    TSDMapItem ..> TSDFramebufferRenderer : creates
    TSDFramebufferRenderer --|> QQuickFramebufferObject_Renderer
    TSDFramebufferRenderer ..> TSDMapItem : synchronizes size and DPI
    TSDMapItem --> TSDWindow : forwards map input
    TSDMapItem ..> QQuickWindow : scene graph invalidation
    TSDFramebufferRenderer ..> TSDWindow : calls renderSceneGraph
    QQuickWindow ..> OpenglWindow : frameSwapped signal

    TSDWindow --|> OpenglWindow
    OpenglWindow --|> QWindow
    TSDWindow --> BusInfoService : bus routes and arrival data
    TSDWindow --> FlightTrackingService : flight data
    TSDWindow --> MapViewModel : map display and operation state
    TSDWindow *-- BaseMapLayer : owns
    TSDWindow *-- StaticMapLayer : owns
    TSDWindow *-- LiveMapLayer : owns
    TSDWindow *-- RoadGraph : owns

    BaseMapLayer --|> MapLayer
    StaticMapLayer --|> MapLayer
    LiveMapLayer --|> MapLayer
    MapLayer *-- LayerParser : owns parser
    ShapefileLayerParser --|> LayerParser
    BusLayerParser --|> LayerParser
    FlightLayerParser --|> LayerParser
```

## Runtime flow

1. `hmiios2014` registers `TSDMapItem` with QML as `MapRenderer`, loads
   `Main.qml`, and finds its `mapViewport` item.
2. The host constructs `TSDWindow` with the bus and flight services and the
   shared `MapViewModel`, then assigns it to the map item.
3. Qt Quick's framebuffer renderer synchronizes the item size and device pixel
   ratio, then calls `TSDWindow::renderSceneGraph()` during the scene-graph
   render pass. `OpenglWindow` prepares the GL state and invokes the
   `TSDWindow` drawing implementation. `QQuickView` presents the composited
   Qt Quick scene in its native child window.
4. `TSDWindow` draws its base, static, and live layers. Parsers prepare
   geometry, mostly on worker threads; the coastal base layer is parsed
   synchronously to establish the base map properties. Geometry is published
   for upload on a render pass, with generation checks to discard stale work.
   Live layers are rebuilt from service and view-model state.
5. `TSDMapItem` forwards map input to the renderer backend. Camera and FPS
   signals are connected back to the host for configuration synchronization
   and display.

The `TSDWindow` name and `QWindow` base reflect the older window-based
renderer. In the current setup, `TSDWindow` supplies the existing OpenGL
drawing and map behavior; its `QWindow` base is not the presenting window.

## Vsync, pacing, and resource lifecycle

- The Debug menu and configuration dialog change `display.vsync` through
  `AppConfigService`. At startup the host requests the configured swap interval
  before showing the window. Runtime changes are queued and coalesced; the
  host recreates the view's native presentation surface with the new
  requested interval. If creation fails, it attempts to restore the previous
  surface, restores the configuration value, and reports an error.
- With Vsync enabled, `OpenglWindow` defers map render requests until
  `QQuickWindow::frameSwapped`. The next animation or deferred render is then requested.
  With Vsync disabled, animation requests do not wait for that signal.
- A swap interval is a request: the graphics backend, driver, or compositor
  can override it. A swap signal is not confirmation that a frame was
  physically displayed. The status bar's **Render FPS** counts map renders per
  nominal one-second timer interval, not monitor presentations.
- The application selects Qt Quick's basic render loop because the legacy map
  renderer shares mutable state with the GUI thread. Qt Quick's threaded,
  Vsync-driven animation driver is therefore not used.
- Qt's window update scheduling can limit uncapped rendering. The optional
  `QT_QPA_UPDATE_IDLE_TIME` setting and its trade-offs are documented in the
  [README](../README.md#uncapped-rendering-performance).
- On scene-graph invalidation, `TSDMapItem` calls
  `releaseSceneGraphResources()`. `TSDWindow::resetGpuResources()` releases
  shaders, buffers, and layer resources; initialization rebuilds the required
  resources when the scene graph renders again.

## Source references

- Host setup and renderer binding: [`hmiios2014.cpp`](../hmiios2014/hmiios2014.cpp#L40)
- QML map item declaration: [`Main.qml`](../hmiios2014/qml/Main.qml#L95)
- QML item and framebuffer renderer: [`TSDMapItem.h`](../hmiios2014/TSDMapItem.h#L13), [`TSDMapItem.cpp`](../hmiios2014/TSDMapItem.cpp#L19)
- Renderer inheritance and layer members: [`TSDWindow.h`](../hmiios2014/TSDWindow.h#L34), [`TSDWindow.h`](../hmiios2014/TSDWindow.h#L158)
- Layer collections and render implementation: [`TSDWindow.cpp`](../hmiios2014/TSDWindow.cpp#L136), [`TSDWindow.cpp`](../hmiios2014/TSDWindow.cpp#L306)
- OpenGL render-pass entry point and pacing: [`OpenglWindow.cpp`](../hmiios2014/OpenglWindow.cpp#L92)
- Presentation surface and swap signal: [`PresentationWindow.cpp`](../hmiios2014/PresentationWindow.cpp#L9), [`hmiios2014.cpp`](../hmiios2014/hmiios2014.cpp#L72)
- Vsync configuration changes: [`hmiios2014.cpp`](../hmiios2014/hmiios2014.cpp#L315)
- Scene-graph resource cleanup: [`TSDMapItem.cpp`](../hmiios2014/TSDMapItem.cpp#L89), [`TSDWindow.cpp`](../hmiios2014/TSDWindow.cpp#L678)
- Layer types, parser ownership, and worker builds: [`MapLayer.h`](../hmiios2014/MapLayer.h#L34), [`MapLayer.cpp`](../hmiios2014/MapLayer.cpp#L63)
