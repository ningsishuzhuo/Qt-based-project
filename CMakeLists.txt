cmake_minimum_required(VERSION 3.21)
project(FinalProjectQt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Multimedia)

# Game module

add_library(qt_port_game STATIC
src/game/game_session.cpp
src/game/game_session.h
src/game/game_state.h
src/game/game_types.cpp
src/game/game_types.h
src/game/level/level_definition.h
)

target_include_directories(qt_port_game PUBLIC src)
target_link_libraries(qt_port_game PUBLIC Qt6::Core)

# Core module

add_library(qt_port_core STATIC
src/app/game_window.cpp
src/app/game_window.h
src/app/scene_types.h

src/audio/audio_types.h

src/platform/input_state.cpp
src/platform/input_state.h
src/platform/resource_paths.cpp
src/platform/resource_paths.h

src/render/asset_store.cpp
src/render/asset_store.h
src/render/sprite_draw.cpp
src/render/sprite_draw.h

src/ui/menu_painter.cpp
src/ui/menu_painter.h
src/ui/ui_controller.cpp
src/ui/ui_controller.h

)

target_include_directories(qt_port_core PUBLIC src)
target_link_libraries(qt_port_core PUBLIC Qt6::Widgets qt_port_game)

# Main application

add_executable(final_project_qt
src/main.cpp
)

target_link_libraries(final_project_qt PRIVATE
qt_port_core
Qt6::Multimedia
)

# Compiler options

if(MSVC)
target_compile_options(qt_port_game PUBLIC /utf-8 /W4)
target_compile_options(qt_port_core PUBLIC /utf-8 /W4)
else()
target_compile_options(qt_port_game PRIVATE -Wall -Wextra -Wpedantic)
target_compile_options(qt_port_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Asset deployment

function(deploy_assets target)
add_custom_command(TARGET ${target} POST_BUILD
COMMAND ${CMAKE_COMMAND} -E copy_directory
"${CMAKE_CURRENT_SOURCE_DIR}/assets"
"$<TARGET_FILE_DIR:${target}>/assets"
VERBATIM
)
endfunction()

deploy_assets(final_project_qt)

# Tests

include(CTest)

if(BUILD_TESTING)
find_package(Qt6 REQUIRED COMPONENTS Test)

# Platform tests
add_executable(qt_port_tests
    tests/tst_platform.cpp
)

target_link_libraries(qt_port_tests PRIVATE
    qt_port_core
    Qt6::Test
)

set_target_properties(qt_port_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/platform_tests"
)

deploy_assets(qt_port_tests)

add_test(NAME qt_port_platform COMMAND qt_port_tests)

set_tests_properties(qt_port_platform PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 30
)

# Menu painter tests
add_executable(qt_port_menu_tests
    tests/tst_menu_painter.cpp
)

target_link_libraries(qt_port_menu_tests PRIVATE
    qt_port_core
    Qt6::Test
)

add_test(NAME qt_port_menu_painter COMMAND qt_port_menu_tests)

set_tests_properties(qt_port_menu_painter PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 30
)

# Game session tests
add_executable(qt_port_game_tests
    tests/tst_game_session.cpp
)

target_link_libraries(qt_port_game_tests PRIVATE
    qt_port_game
    Qt6::Test
)

add_test(NAME qt_port_game_session COMMAND qt_port_game_tests)

set_tests_properties(qt_port_game_session PROPERTIES
    TIMEOUT 30
)

# C-01 UI Controller tests
add_executable(qt_port_ui_controller_tests
    tests/tst_ui_controller.cpp
)

target_link_libraries(qt_port_ui_controller_tests PRIVATE
    qt_port_core
    Qt6::Test
)

add_test(NAME qt_port_ui_controller COMMAND qt_port_ui_controller_tests)

set_tests_properties(qt_port_ui_controller PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 30
)

endif()