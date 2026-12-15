# TSDWindow usage and class diagram

`TSDWindow` is the C++ map-rendering backend. It still inherits `QWindow`
through `OpenglWindow`, but it is no longer displayed as a separate native
window. Instead, its OpenGL output is rendered into the Qt Quick framebuffer
and composited with the QML interface.

```mermaid
classDiagram
    direction TB

    class hmiios2014
    class QQuickWidget
    class MainQML
    class TSDMapItem
    class QQuickFramebufferObject
    class QQuickFramebufferObject_Renderer {
        <<QQuickFramebufferObject::Renderer>>
    }
    class FBO_Renderer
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

    hmiios2014 *-- QQuickWidget : hosts QML
    QQuickWidget o-- MainQML : loads
    MainQML o-- TSDMapItem : MapRenderer item
    hmiios2014 *-- TSDWindow : creates and deletes

    TSDMapItem --|> QQuickFramebufferObject
    TSDMapItem ..> FBO_Renderer : creates
    FBO_Renderer --|> QQuickFramebufferObject_Renderer
    FBO_Renderer --> TSDMapItem : synchronizes size and DPI
    TSDMapItem --> TSDWindow : forwards map input
    FBO_Renderer --> TSDWindow : calls renderSceneGraph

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
   `TSDWindow` drawing implementation.
4. `TSDWindow` draws its base, static, and live layers. The layers use parsers
   to prepare map geometry; live layers are rebuilt from service and view-model
   state.
5. `TSDMapItem` forwards map input to the renderer backend. Camera and FPS
   signals are connected back to the host for configuration synchronization
   and display.

The `TSDWindow` name and `QWindow` base reflect the older window-based
renderer. In the current setup, the QML map item and Qt Quick framebuffer
renderer own the visible rendering surface; `TSDWindow` supplies the existing
OpenGL drawing and map behavior.

## Source references

- Host setup and renderer binding: [`hmiios2014.cpp`](../hmiios2014/hmiios2014.cpp#L40)
- QML map item declaration: [`Main.qml`](../hmiios2014/qml/Main.qml#L404)
- QML item and framebuffer renderer: [`TSDMapItem.h`](../hmiios2014/TSDMapItem.h#L13), [`TSDMapItem.cpp`](../hmiios2014/TSDMapItem.cpp#L19)
- Renderer inheritance and layer members: [`TSDWindow.h`](../hmiios2014/TSDWindow.h#L34), [`TSDWindow.h`](../hmiios2014/TSDWindow.h#L155)
- Layer collections and render implementation: [`TSDWindow.cpp`](../hmiios2014/TSDWindow.cpp#L136), [`TSDWindow.cpp`](../hmiios2014/TSDWindow.cpp#L306)
- OpenGL render-pass entry point: [`OpenglWindow.cpp`](../hmiios2014/OpenglWindow.cpp#L102)
- Layer types and parser ownership: [`MapLayer.h`](../hmiios2014/MapLayer.h#L34)
