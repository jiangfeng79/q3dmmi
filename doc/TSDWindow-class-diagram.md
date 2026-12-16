# TSDWindow usage and class diagram

`TSDWindow` is the C++ map backend. It retains its `QWindow` inheritance
through `OpenglWindow`, but is not the presenting window. `TSDMapItem` builds
native Qt Quick scene-graph nodes for the map; the `QQuickView` hosted by the
top-level widget presents them together with the QML interface. There is no
map framebuffer renderer in this path.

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
    class QQuickItem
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
    class LayerGeometry
    class SceneGraphMapRenderer
    class SceneGraphRoot
    class LayerGeometryNode
    class QSGNode
    class QSGGeometryNode
    class QSGGeometry
    class QSGMaterial
    class WaterMaterial
    class QSGMaterialShader
    class WaterShader
    class triangulatePolygonRings {
        <<function>>
    }
    class createSceneGraphGeometry {
        <<function>>
    }

    hmiios2014 --|> PresentationWindow
    PresentationWindow --|> QMainWindow
    PresentationWindow ..> QQuickView : configures presentation
    hmiios2014 *-- AppConfigService : configuration
    hmiios2014 *-- QWidget : window container
    QWidget *-- QQuickView : native child
    QQuickView --|> QQuickWindow
    QQuickView o-- MainQML : loads
    MainQML o-- TSDMapItem : clipped MapRenderer item
    MainQML o-- AppMenuBar
    MainQML o-- ConfigurationDialog
    AppMenuBar ..> hmiios2014 : display controls
    ConfigurationDialog ..> AppConfigService : edits fields
    AppConfigService ..> hmiios2014 : configuration observer
    hmiios2014 *-- TSDWindow : creates and deletes

    TSDMapItem --|> QQuickItem
    TSDMapItem --> TSDWindow : forwards input and updates
    TSDMapItem ..> QSGNode : returns scene-graph root
    TSDWindow --|> OpenglWindow
    OpenglWindow --|> QWindow
    QQuickWindow ..> OpenglWindow : frameSwapped signal
    TSDWindow --> BusInfoService : bus data
    TSDWindow --> FlightTrackingService : flight data
    TSDWindow --> MapViewModel : display and operation state
    TSDWindow *-- BaseMapLayer
    TSDWindow *-- StaticMapLayer
    TSDWindow *-- LiveMapLayer
    TSDWindow *-- RoadGraph
    TSDWindow ..> SceneGraphMapRenderer : updates map and overlays

    BaseMapLayer --|> MapLayer
    StaticMapLayer --|> MapLayer
    LiveMapLayer --|> MapLayer
    MapLayer *-- LayerParser : owns parser
    MapLayer o-- LayerGeometry : immutable snapshot
    ShapefileLayerParser --|> LayerParser
    BusLayerParser --|> LayerParser
    FlightLayerParser --|> LayerParser
    LayerParser ..> LayerGeometry : produces

    SceneGraphMapRenderer ..> SceneGraphRoot : creates and updates
    SceneGraphRoot --|> QSGNode
    SceneGraphRoot *-- LayerGeometryNode : main and line passes
    LayerGeometryNode --|> QSGNode
    LayerGeometryNode --> MapLayer : reads geometry and visibility
    LayerGeometryNode ..> triangulatePolygonRings : fills polygons
    LayerGeometryNode ..> createSceneGraphGeometry : builds meshes
    createSceneGraphGeometry ..> QSGGeometryNode : creates chunks
    QSGGeometryNode --|> QSGNode
    QSGGeometryNode *-- QSGGeometry
    QSGGeometryNode *-- QSGMaterial
    WaterMaterial --|> QSGMaterial
    WaterMaterial ..> WaterShader : creates
    WaterShader --|> QSGMaterialShader
    SceneGraphMapRenderer ..> WaterMaterial : applies to water meshes
```

`SceneGraphRoot`, `LayerGeometryNode`, `WaterMaterial`, and `WaterShader` are
implementation-private types. The geometry and tessellation helpers shown as
functions are not classes.

## Runtime flow

1. `hmiios2014` registers `TSDMapItem` as QML `MapRenderer`, loads `Main.qml`,
   finds `mapViewport`, constructs `TSDWindow` with the services and shared
   `MapViewModel`, and binds it to the item.
2. `TSDMapItem::updatePaintNode()` calls `TSDWindow::updateSceneGraph()` with
   the previous node, item size, and `QQuickWindow`. Map input is forwarded to
   the backend; fullscreen and close requests go to the host. The viewport's
   `clip: true` confines the map to its QML bounds.
3. On the first update, the coastal base layer is parsed synchronously to
   establish map properties. Other base and static layers are built on worker
   threads. Live layers rebuild from service and view-model state; generation
   checks discard stale live results. Layers publish immutable geometry
   snapshots for the scene graph to consume.
4. `TSDWindow` computes the camera transform and calls
   `SceneGraphMapRenderer::update()`. Its root contains the background, water
   background, transformed main and line passes, and an overlay. Layer nodes
   cache meshes until their geometry or relevant state changes; overlays
   including labels and the compass are rebuilt on updates.
5. GLU tessellates polygon rings with odd-even winding on the CPU.
   `Substract` layers combine rings before filling; `Fill` layers fill rings
   individually. Geometry is split on primitive boundaries into nodes of at
   most 65,532 vertices to fit Qt's 16-bit batch indices. Exact legacy stencil
   and translucent-overlap parity is not yet certified.
6. When **Shader Toys** is enabled, the ocean background and visible inland
   water meshes use the animated water material. Its shader receives time and
   device pixel ratio on updates; disabling it restores the ordinary colors.
   The `QQuickView` composites and presents the resulting scene.

## Vsync, pacing, and resource lifecycle

- The Debug menu and configuration dialog change `display.vsync` through
  `AppConfigService`. The host requests the configured swap interval before
  showing the window. Runtime changes are queued and coalesced; the host
  recreates the view's native presentation surface. If creation fails, it
  attempts to restore the previous surface and configuration and reports an
  error.
- With Vsync enabled, `OpenglWindow` defers map render requests until
  `QQuickWindow::frameSwapped`. With Vsync disabled, animation requests do not
  wait for that signal. A swap interval is only a request and may be
  overridden by the graphics backend, driver, or compositor.
- **Render FPS** counts map scene-graph updates per nominal one-second timer
  interval, not frames physically displayed. The application selects the
  OpenGL Qt Quick backend and basic render loop because the map backend shares
  mutable state with the GUI thread. Uncapped scheduling and
  `QT_QPA_UPDATE_IDLE_TIME` are described in the
  [README](../README.md#uncapped-rendering-performance).
- Qt Quick owns the returned node tree and its scene-graph resources. Geometry
  nodes own their geometry and materials; when nodes are discarded, a later
  update builds a new tree from the backend's layer snapshots. The host
  destroys the view before deleting `TSDWindow`.

## Source references

- Host setup, renderer binding, and pacing: [`hmiios2014.cpp`](../hmiios2014/hmiios2014.cpp#L43)
- QML viewport: [`Main.qml`](../hmiios2014/qml/Main.qml#L95)
- QML item and scene-graph entry point: [`TSDMapItem.h`](../hmiios2014/TSDMapItem.h#L14), [`TSDMapItem.cpp`](../hmiios2014/TSDMapItem.cpp#L38)
- Backend inheritance, layers, and scene-graph update: [`TSDWindow.h`](../hmiios2014/TSDWindow.h#L32), [`TSDWindow.cpp`](../hmiios2014/TSDWindow.cpp#L110)
- Layer snapshots and worker builds: [`MapLayer.h`](../hmiios2014/MapLayer.h#L33), [`MapLayer.cpp`](../hmiios2014/MapLayer.cpp#L57)
- Scene-graph nodes and overlay helpers: [`SceneGraphMapRenderer.cpp`](../hmiios2014/SceneGraphMapRenderer.cpp#L30)
- Tessellation and mesh chunking: [`polygonTessellator.cpp`](../hmiios2014/polygonTessellator.cpp), [`SceneGraphGeometry.cpp`](../hmiios2014/SceneGraphGeometry.cpp#L8)
- Water material and shaders: [`WaterMaterial.cpp`](../hmiios2014/WaterMaterial.cpp#L14), [`water.vert`](../hmiios2014/shaders/water.vert), [`water.frag`](../hmiios2014/shaders/water.frag)
- Presentation surface and swap interval: [`PresentationWindow.cpp`](../hmiios2014/PresentationWindow.cpp#L12), [`OpenglWindow.cpp`](../hmiios2014/OpenglWindow.cpp#L139)
- Graphics backend and render loop: [`main.cpp`](../hmiios2014/main.cpp#L16)
