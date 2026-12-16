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
        "${PROJECT_SOURCE_DIR}/hmiios2014/hmiios2014.qrc"
    )
    target_link_libraries(flightTrailRenderTests PRIVATE Qt6::Gui Qt6::OpenGL)
    add_test(NAME flightTrailRenderTests COMMAND flightTrailRenderTests)
    set_tests_properties(flightTrailRenderTests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        SKIP_RETURN_CODE 77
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
