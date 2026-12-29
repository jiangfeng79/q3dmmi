
file(GLOB PROJECT_SOURCES CONFIGURE_DEPENDS *.cpp *.h *ui *.rc *.qrc)
list(REMOVE_ITEM PROJECT_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/terrain3d.qrc"
    "${CMAKE_CURRENT_SOURCE_DIR}/SyntheticTerrain.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SyntheticTerrain.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainGeometry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainGeometry.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainBuildingLabelItem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainBuildingLabelItem.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainBuildings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainBuildings.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/CoastalTerrain.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/CoastalTerrain.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainRoads.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainRoads.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainRoadGeometry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainRoadGeometry.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainLandUseGeometry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainLandUseGeometry.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainFlightTrailGeometry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TerrainFlightTrailGeometry.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/AircraftGeometry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AircraftGeometry.h"
)
list(APPEND PROJECT_SOURCES
    "${APP_CONFIG_GENERATED_HEADER}"
    "${APP_CONFIG_GENERATED_SOURCE}"
    "${APP_CONFIG_VIEW_HEADER}"
    "${APP_CONFIG_VIEW_SOURCE}"
)

hmiios_add_app_executable(NAME HMIIOS WIN32
    SRC ${PROJECT_SOURCES}
    QT6LIBS Core Gui Widgets Network OpenGLWidgets Quick Qml QuickWidgets
)
add_dependencies(HMIIOS generateAppConfig)
target_include_directories(HMIIOS PRIVATE "${APP_CONFIG_GENERATED_DIR}")
target_link_libraries(HMIIOS PRIVATE OpenGL::GLU)
if(HMIIOS_ENABLE_3D_TERRAIN)
    target_sources(HMIIOS PRIVATE terrain3d.qrc SyntheticTerrain.cpp SyntheticTerrain.h TerrainGeometry.cpp TerrainGeometry.h TerrainBuildingLabelItem.cpp TerrainBuildingLabelItem.h TerrainBuildings.cpp TerrainBuildings.h CoastalTerrain.cpp CoastalTerrain.h TerrainRoads.cpp TerrainRoads.h TerrainRoadGeometry.cpp TerrainRoadGeometry.h TerrainLandUseGeometry.cpp TerrainLandUseGeometry.h TerrainFlightTrailGeometry.cpp TerrainFlightTrailGeometry.h AircraftGeometry.cpp AircraftGeometry.h ocean_fft/OceanFftTexture.cpp ocean_fft/OceanFftTexture.h ocean_fft/OceanFftMesh.cpp ocean_fft/OceanFftMesh.h)
    target_link_libraries(HMIIOS PRIVATE Qt6::Quick3D Qt6::Concurrent Qt6::OpenGL)
    target_compile_definitions(HMIIOS PRIVATE HMIIOS_ENABLE_3D_TERRAIN HMIIOS_DISABLE_RANDOM_TERRAIN)
endif()
qt_add_shaders(HMIIOS water_shaders
    PREFIX "/hmiios2014/shaders"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
    BATCHABLE
    FILES shaders/water.vert shaders/water.frag
)

# Copy sgMap files to the build output directory
add_custom_command(TARGET HMIIOS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:HMIIOS>/sgMap
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/sgMap
        $<TARGET_FILE_DIR:HMIIOS>/sgMap
)

if(HMIIOS_ENABLE_3D_TERRAIN)
    add_custom_command(TARGET HMIIOS POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/buildings3d
            $<TARGET_FILE_DIR:HMIIOS>/buildings3d
    )
endif()

# Add shapelib support if found
if(SHAPELIB_FOUND)
    target_include_directories(HMIIOS PRIVATE ${SHAPELIB_INCLUDE_DIR})
    target_link_libraries(HMIIOS PRIVATE ${SHAPELIB_LIBRARY})
else()
    # If shapelib is not found, we'll need to disable shapefile functionality
    message(WARNING "Shapelib not found. Shapefile support will be disabled.")
endif()

if(WIN32)
    target_link_libraries(HMIIOS PRIVATE opengl32)
endif()

if(MSVC)
    set_property(TARGET HMIIOS
        PROPERTY VS_DEBUGGER_WORKING_DIRECTORY
        ${PROJECT_SOURCE_DIR}/hmiios2014
        )
else()
    set(DEBUG_WORKING_DIR "${CMAKE_BINARY_DIR}/bin")
endif()


set_target_properties(HMIIOS PROPERTIES FOLDER "Main")
