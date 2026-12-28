cmake_minimum_required(VERSION 3.16)
project(TransportPrototype LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets PrintSupport Network)

add_library(transport_core STATIC
    src/model.cpp
    src/binaryio.cpp
    src/auth.cpp
    src/storage.cpp
    src/routeselection.cpp
    src/totals.cpp
    src/cityregistry.cpp
)

target_include_directories(transport_core PUBLIC include)
target_link_libraries(transport_core PUBLIC Qt6::Core PRIVATE Qt6::Network)

add_library(transport_gui STATIC
    gui/window.cpp
    gui/cityregistry.cpp
    gui/citylink.cpp
    gui/session.cpp
    gui/tables.cpp
    gui/backup.cpp
    gui/reports.cpp
    gui/auth.cpp
    gui/dialogs.cpp
    gui/widgets.cpp
)

target_link_libraries(transport_gui PUBLIC
    transport_core
    Qt6::Widgets
    Qt6::PrintSupport
)

add_executable(TransportPrototype WIN32 gui/main.cpp resources/resources.qrc)
set_target_properties(TransportPrototype PROPERTIES OUTPUT_NAME transport)
target_link_libraries(TransportPrototype PRIVATE transport_gui)

if(MSVC)
    target_compile_options(transport_gui PRIVATE /utf-8)
    target_compile_options(transport_core PRIVATE /utf-8)
    target_compile_options(TransportPrototype PRIVATE /utf-8)
endif()

if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)

    install(TARGETS TransportPrototype
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )

    configure_file(
        packaging/TransportPrototype.desktop.in
        TransportPrototype.desktop
        @ONLY
    )

    install(
        FILES ${CMAKE_CURRENT_BINARY_DIR}/TransportPrototype.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
    )

    install(
        FILES resources/transport.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps
        RENAME transport-prototype.png
    )
endif()

include(CTest)

if(BUILD_TESTING)
    add_executable(transport_core_tests tests/core.cpp)
    target_link_libraries(transport_core_tests PRIVATE transport_core)

    add_executable(transport_city_tests tests/cityregistry.cpp)
    target_link_libraries(transport_city_tests PRIVATE transport_core)

    add_executable(transport_session_tests tests/session.cpp)
    target_link_libraries(transport_session_tests PRIVATE transport_gui)

    if(MSVC)
        target_compile_options(transport_city_tests PRIVATE /utf-8)
        target_compile_options(transport_session_tests PRIVATE /utf-8)
        target_compile_options(transport_core_tests PRIVATE /utf-8)
    endif()

    add_test(NAME transport_core COMMAND transport_core_tests)
    add_test(NAME transport_city COMMAND transport_city_tests)
    add_test(NAME transport_session COMMAND transport_session_tests -platform offscreen)
    set_tests_properties(transport_session PROPERTIES TIMEOUT 20)
endif()