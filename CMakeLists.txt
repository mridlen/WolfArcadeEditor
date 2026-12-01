cmake_minimum_required(VERSION 3.21)
project(WolfArcadeEditor VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(MSVC)
    add_compile_options(/W4 /utf-8 /permissive-)
else()
    add_compile_options(-Wall -Wextra)
endif()

# --- Format core: no Qt, usable from tests and tools -----------------------
add_library(uwmfcore STATIC
    src/core/Map.cpp src/core/Map.h
    src/core/Uwmf.cpp src/core/Uwmf.h
    src/core/Wad.cpp src/core/Wad.h
    src/core/Specials.cpp src/core/Specials.h
    src/core/Tools.cpp src/core/Tools.h
)
target_include_directories(uwmfcore PUBLIC src/core)

option(WAE_BUILD_TESTS "Build the format tests" ON)
if(WAE_BUILD_TESTS)
    enable_testing()
    add_executable(uwmf_tests tests/core_tests.cpp)
    target_link_libraries(uwmf_tests PRIVATE uwmfcore)
    add_test(NAME uwmf_tests COMMAND uwmf_tests)
endif()

# --- Editor -----------------------------------------------------------------
option(WAE_BUILD_EDITOR "Build the Qt editor" ON)
if(WAE_BUILD_EDITOR)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
    qt_standard_project_setup()

    qt_add_executable(wolfarcade-editor WIN32 MACOSX_BUNDLE
        src/main.cpp
        src/res/GameData.cpp src/res/GameData.h
        src/ui/Document.cpp src/ui/Document.h
        src/ui/MapView.cpp src/ui/MapView.h
        src/ui/Panels.cpp src/ui/Panels.h
        src/ui/Dialogs.cpp src/ui/Dialogs.h
        src/ui/MainWindow.cpp src/ui/MainWindow.h
    )
    target_include_directories(wolfarcade-editor PRIVATE src)
    target_link_libraries(wolfarcade-editor PRIVATE uwmfcore Qt6::Widgets)

    file(GLOB_RECURSE GAME_RESOURCES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} resources/game/*)
    qt_add_resources(wolfarcade-editor gamedata
        PREFIX "/"
        BASE resources
        FILES ${GAME_RESOURCES}
    )

    set_target_properties(wolfarcade-editor PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "WolfArcade Editor"
        MACOSX_BUNDLE_GUI_IDENTIFIER "net.wolfarcade.editor"
    )

    install(TARGETS wolfarcade-editor
        BUNDLE DESTINATION .
        RUNTIME DESTINATION bin)
endif()

if(WAE_BUILD_TESTS)
    add_executable(make_sample tests/make_sample.cpp)
    target_link_libraries(make_sample PRIVATE uwmfcore)
    if(WAE_BUILD_EDITOR)
        find_package(Qt6 COMPONENTS Test QUIET)
        if(Qt6Test_FOUND)
            qt_add_executable(ui_tests tests/ui_tests.cpp
                src/res/GameData.cpp src/ui/Document.cpp src/ui/MapView.cpp)
            target_include_directories(ui_tests PRIVATE src)
            target_link_libraries(ui_tests PRIVATE uwmfcore Qt6::Widgets Qt6::Test)
            qt_add_resources(ui_tests gamedata_test PREFIX "/" BASE resources FILES ${GAME_RESOURCES})
            add_test(NAME ui_tests COMMAND ui_tests)
        endif()
    endif()
endif()
