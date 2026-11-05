cmake_minimum_required(VERSION 3.21)
project(FinalProjectQt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Multimedia)

add_library(qt_port_core STATIC
    src/app/game_window.cpp
    src/app/game_window.h
    src/platform/input_state.h
    src/platform/resource_paths.cpp
    src/platform/resource_paths.h

    src/render/asset_store.cpp
    src/render/asset_store.h
    src/render/sprite_draw.cpp
    src/render/sprite_draw.h
)
target_include_directories(qt_port_core PUBLIC src)
target_link_libraries(qt_port_core PUBLIC Qt6::Widgets)

add_executable(final_project_qt src/main.cpp)
target_link_libraries(final_project_qt PRIVATE qt_port_core Qt6::Multimedia)

if(MSVC)
    target_compile_options(qt_port_core PUBLIC /utf-8 /W4)
else()
    target_compile_options(qt_port_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Resolve assets relative to each executable, including multi-config builds.
function(deploy_assets target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:${target}>/assets"
        VERBATIM
    )
endfunction()
deploy_assets(final_project_qt)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(qt_port_tests tests/tst_platform.cpp)
    target_link_libraries(qt_port_tests PRIVATE qt_port_core Qt6::Test)
    deploy_assets(qt_port_tests)
    add_test(NAME qt_port_platform COMMAND qt_port_tests)
    set_tests_properties(qt_port_platform PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )
endif()
