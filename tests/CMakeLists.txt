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

add_executable(eblMeasurementTests eblMeasurementTests.cpp)
target_include_directories(eblMeasurementTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(eblMeasurementTests PRIVATE Qt6::Gui)
add_test(NAME eblMeasurementTests COMMAND eblMeasurementTests)

add_executable(syntheticTerrainTests
    syntheticTerrainTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/SyntheticTerrain.cpp"
)
target_include_directories(syntheticTerrainTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(syntheticTerrainTests PRIVATE Qt6::Core Qt6::Gui)
add_test(NAME syntheticTerrainTests COMMAND syntheticTerrainTests)

add_executable(flatTerrainTests
    syntheticTerrainTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/SyntheticTerrain.cpp"
)
target_include_directories(flatTerrainTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(flatTerrainTests PRIVATE Qt6::Core Qt6::Gui)
target_compile_definitions(flatTerrainTests PRIVATE HMIIOS_DISABLE_RANDOM_TERRAIN)
add_test(NAME flatTerrainTests COMMAND flatTerrainTests)

add_executable(coastalTerrainTests
    coastalTerrainTests.cpp
    "${PROJECT_SOURCE_DIR}/hmiios2014/ocean_fft/OceanFftMesh.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/CoastalTerrain.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/SyntheticTerrain.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainRoads.cpp"
    "${PROJECT_SOURCE_DIR}/hmiios2014/polygonTessellator.cpp"
)
target_include_directories(coastalTerrainTests PRIVATE "${PROJECT_SOURCE_DIR}/hmiios2014")
target_link_libraries(coastalTerrainTests PRIVATE Qt6::Core Qt6::Gui OpenGL::GLU)
add_test(NAME coastalTerrainTests COMMAND coastalTerrainTests)
set_tests_properties(coastalTerrainTests PROPERTIES ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1" TIMEOUT 90)
if(SHAPELIB_FOUND)
    target_sources(coastalTerrainTests PRIVATE
        "${PROJECT_SOURCE_DIR}/hmiios2014/layerParser.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/shpReader.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/dbfReader.cpp")
    target_include_directories(coastalTerrainTests PRIVATE "${SHAPELIB_INCLUDE_DIR}")
    target_link_libraries(coastalTerrainTests PRIVATE "${SHAPELIB_LIBRARY}")
    target_compile_definitions(coastalTerrainTests PRIVATE COASTAL_MAP_TEST)
    add_test(NAME coastalTerrainMapTests COMMAND coastalTerrainTests --map)
    set_tests_properties(coastalTerrainMapTests PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/hmiios2014"
        ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1"
        TIMEOUT 90)
endif()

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
if(HMIIOS_ENABLE_3D_TERRAIN)
    target_sources(qmlBootstrapTests PRIVATE
        "${PROJECT_SOURCE_DIR}/hmiios2014/terrain3d.qrc"
        "${PROJECT_SOURCE_DIR}/hmiios2014/ocean_fft/OceanFftTexture.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/ocean_fft/OceanFftTexture.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/ocean_fft/OceanFftMesh.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/ocean_fft/OceanFftMesh.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainGeometry.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainGeometry.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainBuildingLabelItem.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainBuildingLabelItem.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainBuildings.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainBuildings.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainRoads.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainRoadGeometry.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainRoadGeometry.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainLandUseGeometry.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainLandUseGeometry.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/busLayerParser.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/roadGraph.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/shpReader.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/dbfReader.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainFlightTrailGeometry.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/TerrainFlightTrailGeometry.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/AircraftGeometry.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/AircraftGeometry.h"
        "${PROJECT_SOURCE_DIR}/hmiios2014/SyntheticTerrain.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/CoastalTerrain.cpp"
        "${PROJECT_SOURCE_DIR}/hmiios2014/polygonTessellator.cpp")
    target_link_libraries(qmlBootstrapTests PRIVATE Qt6::Quick3D Qt6::Concurrent Qt6::Network Qt6::OpenGL OpenGL::GLU)
    if(SHAPELIB_FOUND)
        target_include_directories(qmlBootstrapTests PRIVATE "${SHAPELIB_INCLUDE_DIR}")
        target_link_libraries(qmlBootstrapTests PRIVATE "${SHAPELIB_LIBRARY}")
    endif()
    target_compile_definitions(qmlBootstrapTests PRIVATE HMIIOS_ENABLE_3D_TERRAIN HMIIOS_DISABLE_RANDOM_TERRAIN)
    add_test(NAME oceanFftTests COMMAND qmlBootstrapTests --ocean-fft)
    set_tests_properties(oceanFftTests PROPERTIES
        ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1"
        SKIP_RETURN_CODE 77
        TIMEOUT 30)
    add_test(NAME buildingStreamingTests COMMAND qmlBootstrapTests --building-streaming)
    add_test(NAME buildingStreamingErrorTests COMMAND qmlBootstrapTests --building-streaming-invalid)
    add_test(NAME buildingStreamingCloseTests COMMAND qmlBootstrapTests --building-streaming-close)
    add_test(NAME terrainBusRouteTests COMMAND qmlBootstrapTests --terrain-bus-routes)
    add_test(NAME terrainLandUseTests COMMAND qmlBootstrapTests --terrain-land-use)
    set_tests_properties(buildingStreamingTests buildingStreamingErrorTests buildingStreamingCloseTests
        terrainBusRouteTests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 60)
    if(SHAPELIB_FOUND)
        set_tests_properties(terrainLandUseTests PROPERTIES
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/hmiios2014"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1"
            SKIP_RETURN_CODE 77
            TIMEOUT 90)
    else()
        set_tests_properties(terrainLandUseTests PROPERTIES DISABLED TRUE)
    endif()
    add_test(NAME terrainPreviewRenderTests COMMAND qmlBootstrapTests --terrain-preview)
    add_test(NAME terrainPreviewHiDpiRenderTests COMMAND qmlBootstrapTests --terrain-preview)
    set_tests_properties(terrainPreviewRenderTests PROPERTIES
        ENVIRONMENT "QSG_RHI_BACKEND=opengl;QSG_RENDER_LOOP=basic;QT_QPA_UPDATE_IDLE_TIME=0;QT_FORCE_STDERR_LOGGING=1"
        SKIP_RETURN_CODE 77
        TIMEOUT 90)
    if(NOT WIN32)
        set_tests_properties(terrainPreviewRenderTests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QSG_RHI_BACKEND=opengl;QSG_RENDER_LOOP=basic;QT_QPA_UPDATE_IDLE_TIME=0;QT_FORCE_STDERR_LOGGING=1")
    endif()
    get_property(terrain_preview_environment TEST terrainPreviewRenderTests PROPERTY ENVIRONMENT)
    set_tests_properties(terrainPreviewRenderTests terrainPreviewHiDpiRenderTests PROPERTIES
        RESOURCE_LOCK terrain-preview-window)
    set_tests_properties(terrainPreviewHiDpiRenderTests PROPERTIES
        ENVIRONMENT "${terrain_preview_environment};QT_SCALE_FACTOR=2"
        SKIP_RETURN_CODE 77
        TIMEOUT 90)
    if(SHAPELIB_FOUND)
        target_sources(qmlBootstrapTests PRIVATE
            "${PROJECT_SOURCE_DIR}/hmiios2014/layerParser.cpp")
        target_compile_definitions(qmlBootstrapTests PRIVATE HMIIOS_TERRAIN_MAP_TEST)
        add_test(NAME terrainWaterMapRenderTests COMMAND qmlBootstrapTests --terrain-map-water)
        set_tests_properties(terrainWaterMapRenderTests PROPERTIES
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/hmiios2014"
            ENVIRONMENT "${terrain_preview_environment}"
            RESOURCE_LOCK terrain-preview-window
            SKIP_RETURN_CODE 77
            TIMEOUT 90)
    endif()
endif()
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
