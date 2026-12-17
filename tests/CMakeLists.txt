add_executable(appConfigTests
    appConfigTests.cpp
    "${APP_CONFIG_GENERATED_SOURCE}"
    "${APP_CONFIG_GENERATED_HEADER}"
    "${APP_CONFIG_EVENTS}"
)

add_dependencies(appConfigTests generateAppConfig)
target_include_directories(appConfigTests PRIVATE "${APP_CONFIG_GENERATED_DIR}")
target_link_libraries(appConfigTests PRIVATE Qt6::Core Qt6::Gui)
target_compile_definitions(appConfigTests PRIVATE APP_CONFIG_SCHEMA_PATH="${APP_CONFIG_SCHEMA}")

add_test(NAME appConfigTests COMMAND appConfigTests)

find_package(Qt6 COMPONENTS Network Qml Quick REQUIRED)

add_executable(busInfoServiceTests
    busInfoServiceTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/BusInfoService.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/busRoute.h"
    "${PROJECT_SOURCE_DIR}/hmiios2014/busTracker.h"
)
target_include_directories(busInfoServiceTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(busInfoServiceTests PRIVATE Qt6::Core Qt6::Network)
add_test(NAME busInfoServiceTests COMMAND busInfoServiceTests)

add_executable(flightTrackingServiceTests
    flightTrackingServiceTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/FlightTrackingService.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/flightTracker.h"
)
target_include_directories(flightTrackingServiceTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(flightTrackingServiceTests PRIVATE Qt6::Core Qt6::Network)
add_test(NAME flightTrackingServiceTests COMMAND flightTrackingServiceTests)

add_executable(mapViewModelTests
    mapViewModelTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/MapViewModel.h"
)
target_include_directories(mapViewModelTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(mapViewModelTests PRIVATE Qt6::Core)
add_test(NAME mapViewModelTests COMMAND mapViewModelTests)

add_executable(polygonTessellationTests
    polygonTessellationTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/polygonTessellator.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/SceneGraphGeometry.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/SceneGraphMapRenderer.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/WaterMaterial.cpp"
)
target_include_directories(polygonTessellationTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(polygonTessellationTests PRIVATE OpenGL::GLU Qt6::Quick)
qt_add_shaders(polygonTessellationTests water_test_shaders
    PREFIX "/hmiios2014/shaders"
    BASE "${PROJECT_SOURCE_DIR}/hmiios2014/shaders"
    BATCHABLE
    FILES "${PROJECT_SOURCE_DIR}/hmiios2014/shaders/water.vert"
          "${PROJECT_SOURCE_DIR}/hmiios2014/shaders/water.frag"
)
if(SHAPELIB_FOUND)
    target_sources(polygonTessellationTests PRIVATE
        "${PROJECT_SOURCE_DIR}/hmiios2014/layerParser.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/shpReader.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/dbfReader.cpp"
    )
    target_include_directories(polygonTessellationTests PRIVATE "${SHAPELIB_INCLUDE_DIR}")
    target_link_libraries(polygonTessellationTests PRIVATE Qt6::Core Qt6::Gui Qt6::Quick "${SHAPELIB_LIBRARY}")
    target_compile_definitions(polygonTessellationTests PRIVATE POLYGON_TESSELLATION_MAP_TEST)
endif()
add_test(NAME polygonTessellationTests COMMAND polygonTessellationTests)
set_tests_properties(polygonTessellationTests PROPERTIES TIMEOUT 90)
if(SHAPELIB_FOUND)
    set_tests_properties(polygonTessellationTests PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME sceneGraphWaterRenderTests COMMAND polygonTessellationTests --scene-graph)
    add_test(NAME buildingRenderTests COMMAND polygonTessellationTests --buildings)
    add_test(NAME minorRoadRenderTests COMMAND polygonTessellationTests --minor-roads)
    set_tests_properties(buildingRenderTests minorRoadRenderTests PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        ENVIRONMENT "QSG_RHI_BACKEND=opengl;QSG_RENDER_LOOP=basic;QT_QPA_UPDATE_IDLE_TIME=0"
        SKIP_RETURN_CODE 77
        TIMEOUT 90)
    if(NOT WIN32)
        set_tests_properties(buildingRenderTests minorRoadRenderTests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QSG_RHI_BACKEND=opengl;QSG_RENDER_LOOP=basic;QT_QPA_UPDATE_IDLE_TIME=0")
    endif()
    set_tests_properties(sceneGraphWaterRenderTests PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        ENVIRONMENT "QSG_RHI_BACKEND=opengl"
        SKIP_RETURN_CODE 77
        TIMEOUT 90)
    if(NOT WIN32)
        set_tests_properties(sceneGraphWaterRenderTests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QSG_RHI_BACKEND=opengl")
    endif()
    add_test(NAME waterEffectRenderTests COMMAND polygonTessellationTests --water-effect)
    set_tests_properties(waterEffectRenderTests PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        ENVIRONMENT "QSG_RHI_BACKEND=opengl"
        SKIP_RETURN_CODE 77
        TIMEOUT 90)
    if(NOT WIN32)
        set_tests_properties(waterEffectRenderTests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QSG_RHI_BACKEND=opengl")
    endif()
endif()

add_executable(appConfigServiceTests
    appConfigServiceTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/AppConfigService.cpp"
    "${APP_CONFIG_GENERATED_SOURCE}"
    "${APP_CONFIG_GENERATED_HEADER}"
    "${APP_CONFIG_EVENTS}"
)
add_dependencies(appConfigServiceTests generateAppConfig)
target_include_directories(appConfigServiceTests PRIVATE
    "${PROJECT_SOURCE_DIR}/hmiios2014"
    "${APP_CONFIG_GENERATED_DIR}"
)
target_link_libraries(appConfigServiceTests PRIVATE Qt6::Core Qt6::Gui)
target_compile_definitions(appConfigServiceTests PRIVATE APP_CONFIG_SCHEMA_PATH="${APP_CONFIG_SCHEMA}")
add_test(NAME appConfigServiceTests COMMAND appConfigServiceTests)

add_executable(qmlBootstrapTests
    qmlBootstrapTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/MapViewModel.h"
    "${PROJECT_SOURCE_DIR}/hmiios2014/hmiios2014.qrc"
)
target_include_directories(qmlBootstrapTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(qmlBootstrapTests PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
add_test(NAME qmlBootstrapTests COMMAND qmlBootstrapTests)
set_tests_properties(qmlBootstrapTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(presentationWindowTests
    presentationWindowTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/PresentationWindow.cpp"
)
target_include_directories(presentationWindowTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(presentationWindowTests PRIVATE Qt6::Widgets Qt6::QuickWidgets Qt6::Qml Qt6::Quick)
add_test(NAME presentationWindowTests COMMAND presentationWindowTests)
set_tests_properties(presentationWindowTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

add_executable(renderFpsTests
    renderFpsTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/OpenglWindow.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/OpenglWindow.h"
)
target_include_directories(renderFpsTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(renderFpsTests PRIVATE Qt6::Gui Qt6::OpenGL)
add_test(NAME renderFpsTests COMMAND renderFpsTests)
set_tests_properties(renderFpsTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

if(SHAPELIB_FOUND)
    add_executable(flightTrailTests
        flightTrailTests.cpp
        "${PROJECT_SOURCE_DIR}/hmiios2014/flightLayerParser.cpp"
    )
    target_include_directories(flightTrailTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014" "${SHAPELIB_INCLUDE_DIR}")
    target_link_libraries(flightTrailTests PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
    add_test(NAME flightTrailTests COMMAND flightTrailTests)

    add_executable(flightTrailRenderTests
        flightTrailRenderTests.cpp
        "${PROJECT_SOURCE_DIR}/hmiios2014/BusInfoService.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/FlightTrackingService.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/MapLayer.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/MapViewModel.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/OpenglWindow.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/SceneGraphGeometry.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/SceneGraphMapRenderer.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TSDWindow.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TSDMapItem.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/WaterMaterial.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/busLayerParser.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/busRoute.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/busTracker.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/dbfReader.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/flightLayerParser.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/flightTracker.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/layerParser.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/polygonTessellator.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/roadGraph.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/shpReader.cpp"
    )
    target_include_directories(flightTrailRenderTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014" "${SHAPELIB_INCLUDE_DIR}")
    target_link_libraries(flightTrailRenderTests PRIVATE Qt6::Widgets Qt6::Quick Qt6::Network Qt6::OpenGL
        OpenGL::GLU "${SHAPELIB_LIBRARY}")
    qt_add_shaders(flightTrailRenderTests water_trail_test_shaders
        PREFIX "/hmiios2014/shaders"
        BASE "${PROJECT_SOURCE_DIR}/hmiios2014/shaders"
        BATCHABLE
        FILES "${PROJECT_SOURCE_DIR}/hmiios2014/shaders/water.vert"
              "${PROJECT_SOURCE_DIR}/hmiios2014/shaders/water.frag"
    )
    add_test(NAME flightTrailRenderTests COMMAND flightTrailRenderTests)
    add_test(NAME fullMapRenderTests COMMAND flightTrailRenderTests --full-map)
    add_test(NAME fullMapVsyncRenderTests COMMAND flightTrailRenderTests --full-map-vsync)
    add_test(NAME overlayRenderTests COMMAND flightTrailRenderTests --overlay)
    add_test(NAME mapLabelRenderTests COMMAND flightTrailRenderTests --labels)
    add_test(NAME roadAlphaRenderTests COMMAND flightTrailRenderTests --road-alpha)
    add_test(NAME motorwayAlphaRenderTests COMMAND flightTrailRenderTests --motorway-alpha)
    add_test(NAME mainRoadAlphaRenderTests COMMAND flightTrailRenderTests --main-road-alpha)
    add_test(NAME sceneGraphAlphaRenderTests COMMAND flightTrailRenderTests --alpha)
    set_tests_properties(fullMapRenderTests fullMapVsyncRenderTests PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/hmiios2014"
        ENVIRONMENT "QSG_RHI_BACKEND=opengl;QT_QPA_UPDATE_IDLE_TIME=0"
        SKIP_RETURN_CODE 77
        TIMEOUT 90)
    set_tests_properties(overlayRenderTests mapLabelRenderTests roadAlphaRenderTests motorwayAlphaRenderTests
        mainRoadAlphaRenderTests sceneGraphAlphaRenderTests PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/hmiios2014"
        ENVIRONMENT "QSG_RHI_BACKEND=opengl"
        SKIP_RETURN_CODE 77
        TIMEOUT 90)
    set_tests_properties(flightTrailRenderTests PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/hmiios2014"
        ENVIRONMENT "QSG_RHI_BACKEND=opengl"
        SKIP_RETURN_CODE 77
        TIMEOUT 90
    )
    add_executable(roadGraphTests
        roadGraphTests.cpp
        "${PROJECT_SOURCE_DIR}/hmiios2014/roadGraph.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/shpReader.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/dbfReader.cpp"
    )
    target_include_directories(roadGraphTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014" "${SHAPELIB_INCLUDE_DIR}")
    target_link_libraries(roadGraphTests PRIVATE Qt6::Core Qt6::Gui "${SHAPELIB_LIBRARY}")
    add_test(NAME roadGraphTests COMMAND roadGraphTests)
endif()
