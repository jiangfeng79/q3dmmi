QT += core gui widgets network opengl qml quick quickwidgets
greaterThan(QT_MAJOR_VERSION, 5): QT += openglwidgets

CONFIG += qt c++20 warn_on
!contains(CONFIG, no_terrain3d): CONFIG += terrain3d
contains(CONFIG, terrain3d):!contains(CONFIG, no_terrain3d) {
    !qtHaveModule(quick3d): error(Qt Quick 3D is required for CONFIG+=terrain3d)
    QT += quick3d concurrent
    DEFINES += HMIIOS_ENABLE_3D_TERRAIN HMIIOS_DISABLE_RANDOM_TERRAIN
    RESOURCES += terrain3d.qrc
    SOURCES += SyntheticTerrain.cpp TerrainGeometry.cpp TerrainBuildingLabelItem.cpp TerrainBuildings.cpp CoastalTerrain.cpp TerrainRoads.cpp TerrainRoadGeometry.cpp TerrainLandUseGeometry.cpp TerrainFlightTrailGeometry.cpp AircraftGeometry.cpp ocean_fft/OceanFftTexture.cpp ocean_fft/OceanFftMesh.cpp
    HEADERS += SyntheticTerrain.h TerrainGeometry.h TerrainBuildingLabelItem.h TerrainBuildings.h TerrainBuildingLabels.h CoastalTerrain.h TerrainRoads.h TerrainRoadGeometry.h TerrainLandUseGeometry.h TerrainFlightTrailGeometry.h AircraftGeometry.h ocean_fft/OceanFftTexture.h ocean_fft/OceanFftMesh.h
}

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0
TARGET = q3dmmi
TEMPLATE = app

SOURCES += \
    AppConfigService.cpp \
    BusInfoService.cpp \
    FlightTrackingService.cpp \
    PresentationWindow.cpp \
    SceneGraphGeometry.cpp \
    SceneGraphMapRenderer.cpp \
    TSDMapItem.cpp \
    OpenglWindow.cpp \
    TSDWindow.cpp \
    WaterMaterial.cpp \
    busLayerParser.cpp \
    dbfReader.cpp \
    flightLayerParser.cpp \
    appConfigEvents.cpp \
    hmiios2014.cpp \
    layerParser.cpp \
    main.cpp \
    shpReader.cpp \
    MapLayer.cpp \
    polygonTessellator.cpp \
    roadGraph.cpp \
    ../build/generated/appConfig/appConfig.cpp \
    ../build/generated/appConfig/appConfigView.cpp

HEADERS += \
    EblMeasurement.h \
    liveMarkerLabels.h \
    AppConfigService.h \
    landUseMask.h \
    BusInfoService.h \
    FlightTrackingService.h \
    MapViewModel.h \
    PresentationWindow.h \
    SceneGraphGeometry.h \
    SceneGraphMapRenderer.h \
    TSDMapItem.h \
    WaterMaterial.h \
    OpenglWindow.h \
    TSDWindow.h \
    busLayerParser.h \
    busRoute.h \
    busTracker.h \
    dbfReader.h \
    flightLayerParser.h \
    flightTracker.h \
    geoTransform.h \
    hmiios2014.h \
    landUseColors.h \
    layerGeometry.h \
    layerParser.h \
    mrt.h \
    shpReader.h \
    MapLayer.h \
    polygonTessellator.h \
    WorkerEntry.h \
    roadGraph.h \
    ../build/generated/appConfig/appConfig.h \
    ../build/generated/appConfig/appConfigView.h

TRANSLATIONS = hmiios2014_en.ts \
               hmiios2014_zh.ts

INCLUDEPATH += $$PWD/../../shapelib-1.6.3/ $$PWD/../build/generated/appConfig

APP_CONFIG_DIR = $$clean_path($$PWD/../build/generated/appConfig)
APP_CONFIG_SCHEMA = $$clean_path($$PWD/config.json)
APP_CONFIG_EVENTS = $$clean_path($$PWD/appConfigEvents.cpp)
APP_CONFIG_HEADER = $$APP_CONFIG_DIR/appConfig.h

win32 {
    !exists($$APP_CONFIG_HEADER) {
        # AppVeyor / Visual Studio 2022 builds use cmd.exe, not MSYS2 bash.
        # Let CMake resolve the Visual Studio configuration-specific executable path.
        system("cd /d \"$$PWD/..\" && cmake -S . -B build && cmake --build build --target generateAppConfig --config Release")
    }
    PRE_TARGETDEPS += $$APP_CONFIG_HEADER
}

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

win32 {
    SHAPELIB_DIR = $$PWD/../../shapelib-1.6.3
    exists($$SHAPELIB_DIR/shapefil.h) {
        INCLUDEPATH += $$SHAPELIB_DIR
        exists($$SHAPELIB_DIR/libshp.a): LIBS += -L$$SHAPELIB_DIR -lshp
        else:exists($$SHAPELIB_DIR/shapelib.lib): LIBS += -L$$SHAPELIB_DIR -lshapelib
        else:exists($$SHAPELIB_DIR/shp.lib): LIBS += -L$$SHAPELIB_DIR -lshp
        else: LIBS += -lshp
    }
    else: LIBS += -lshp
    LIBS += -lopengl32 -lglu32
}
else:unix {
    exists(/usr/local/include/shapelib/shapefil.h) {
        INCLUDEPATH += /usr/local/include/shapelib
    }
    exists(/usr/local/lib/libshp.so): LIBS += -L/usr/local/lib
    LIBS += -lshp
    macx: LIBS += -framework OpenGL
    else: LIBS += -lGLU
}

# Compile and embed the same batchable shaders and resource paths as CMake.
WATER_SHADER_BUILD = release
CONFIG(debug, debug|release): WATER_SHADER_BUILD = debug
WATER_SHADER_QRC = $$OUT_PWD/water_shaders_$${WATER_SHADER_BUILD}.qrc
WATER_SHADER_VERT_QSB = water_$${WATER_SHADER_BUILD}.vert.qsb
WATER_SHADER_FRAG_QSB = water_$${WATER_SHADER_BUILD}.frag.qsb
WATER_SHADER_VERT = $$PWD/shaders/water.vert
WATER_SHADER_FRAG = $$PWD/shaders/water.frag
WATER_SHADER_QRC_CONTENT = \
    "<RCC>" \
    "  <qresource prefix=\"/hmiios2014/shaders\">" \
    "    <file alias=\"water.vert.qsb\">$${WATER_SHADER_VERT_QSB}</file>" \
    "    <file alias=\"water.frag.qsb\">$${WATER_SHADER_FRAG_QSB}</file>" \
    "  </qresource>" \
    "</RCC>"
!write_file($$WATER_SHADER_QRC, WATER_SHADER_QRC_CONTENT): error(Cannot write water shader resource file)
WATER_SHADER_RESOURCES = $$WATER_SHADER_QRC
water_shaders.input = WATER_SHADER_RESOURCES
# Match Qt's RCC output directories for MSVC's batched source compilation.
water_shaders.output = $${WATER_SHADER_BUILD}/qrc_water_shaders_$${WATER_SHADER_BUILD}.cpp
water_shaders.variable_out = SOURCES
water_shaders.CONFIG += target_predeps
# NMAKE can silently skip unquoted commands starting with C:/.
qtPrepareTool(WATER_QSB, qsb)
qtPrepareLibExecTool(WATER_RCC, rcc)
water_shaders.depends = $$WATER_SHADER_VERT $$WATER_SHADER_FRAG $$WATER_QSB_EXE $$WATER_RCC_EXE
water_shaders.commands = $$WATER_QSB --qt6 -b -o $$shell_quote($$shell_path($$OUT_PWD/$$WATER_SHADER_VERT_QSB)) $$shell_quote($$shell_path($$WATER_SHADER_VERT)) && \
    $$WATER_QSB --qt6 -b -o $$shell_quote($$shell_path($$OUT_PWD/$$WATER_SHADER_FRAG_QSB)) $$shell_quote($$shell_path($$WATER_SHADER_FRAG)) && \
    $$WATER_RCC -name water_shaders ${QMAKE_FILE_IN} -o ${QMAKE_FILE_OUT}
# Follow Qt's RCC recipe format: each tool runs separately and errors stop make.
water_shaders.commands ~= s/&&/$$escape_expand(\\n\\t)/g
QMAKE_EXTRA_COMPILERS += water_shaders
QMAKE_CLEAN += $$OUT_PWD/$$WATER_SHADER_VERT_QSB $$OUT_PWD/$$WATER_SHADER_FRAG_QSB

DISTFILES += \
    hmiios2014.aps \
    hmiios2014.exe \
    hmiios2014.ico \
    hmiios2014.qph \
    hmiios2014_en.qm \
    hmiios2014_en.ts \
    hmiios2014_zh.qm \
    hmiios2014_zh.ts \
    q3dmmi.pro.user \
    shaders/water.vert \
    shaders/water.frag

RESOURCES += \
    hmiios2014.qrc
