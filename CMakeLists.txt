cmake_minimum_required(VERSION 3.21)
project(FinalProjectQt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Multimedia)

add_library(qt_port_game STATIC
    src/game/game_session.cpp
    src/game/game_session.h
    src/game/game_state.h
    src/game/game_types.cpp
    src/game/game_types.h
    src/game/level/level_definition.h
    src/game/level/icefield_layout.cpp
    src/game/level/icefield_layout.h
    src/game/level/level_controller.cpp
    src/game/level/level_controller.h
)

target_include_directories(qt_port_game PUBLIC src)
target_link_libraries(qt_port_game PUBLIC Qt6::Core)

add_library(qt_port_core STATIC
    src/app/game_window.cpp
    src/app/game_window.h
    src/app/scene_controller.cpp
    src/app/scene_controller.h
    src/app/scene_types.h
    src/audio/audio_types.h
    src/audio/audio_service.h
    src/audio/audio_service.cpp
    src/platform/input_state.cpp
    src/platform/input_state.h
    src/platform/resource_paths.cpp
    src/platform/resource_paths.h
    src/platform/viewport_transform.cpp
    src/platform/viewport_transform.h

    src/render/game_renderer.h
    src/render/game_renderer.cpp

    src/render/hud_renderer.h
    src/render/hud_renderer.cpp

    src/render/minimap_renderer.h
    src/render/minimap_renderer.cpp

    src/render/asset_store.cpp
    src/render/asset_store.h
    src/render/sprite_draw.cpp
    src/render/sprite_draw.h
    src/render/world_entity_renderer.cpp
    src/render/world_entity_renderer.h

    src/ui/ui_controller.cpp
    src/ui/ui_controller.h
    src/ui/menu_painter.cpp
    src/ui/menu_painter.h
)

target_include_directories(qt_port_core PUBLIC src)
target_link_libraries(qt_port_core PUBLIC Qt6::Widgets Qt6::Multimedia qt_port_game)

add_executable(final_project_qt src/main.cpp)
target_link_libraries(final_project_qt PRIVATE qt_port_core)

if(MSVC)
    target_compile_options(qt_port_game PUBLIC /utf-8 /W4)
    target_compile_options(qt_port_core PUBLIC /utf-8 /W4)
else()
    target_compile_options(qt_port_game PRIVATE -Wall -Wextra -Wpedantic)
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

    # A-01 / platform tests.
    add_executable(qt_port_tests tests/tst_platform.cpp)
    target_link_libraries(qt_port_tests PRIVATE qt_port_core Qt6::Test)

    set_target_properties(qt_port_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/platform_tests"
    )

    deploy_assets(qt_port_tests)

    add_test(NAME qt_port_platform COMMAND qt_port_tests)
    set_tests_properties(qt_port_platform PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )

    # A-02 input and scene controller tests.
    add_executable(qt_port_input_scene_tests tests/tst_input_scene.cpp)
    target_link_libraries(qt_port_input_scene_tests PRIVATE qt_port_core Qt6::Test)

    add_test(NAME qt_port_input_scene COMMAND qt_port_input_scene_tests)
    set_tests_properties(qt_port_input_scene PROPERTIES TIMEOUT 30)

    # C-01 menu painter hit-testing tests.
    add_executable(qt_port_menu_tests tests/tst_menu_painter.cpp)
    target_link_libraries(qt_port_menu_tests PRIVATE qt_port_core Qt6::Test)

    add_test(NAME qt_port_menu_painter COMMAND qt_port_menu_tests)
    set_tests_properties(qt_port_menu_painter PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )

    # C-01 UI controller interaction tests.
    add_executable(qt_port_ui_tests tests/tst_ui_controller.cpp)
    target_link_libraries(qt_port_ui_tests PRIVATE qt_port_core Qt6::Test)

    add_test(NAME qt_port_ui_controller COMMAND qt_port_ui_tests)
    set_tests_properties(qt_port_ui_controller PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )

    # C-01 GameWindow integration tests.
    add_executable(qt_port_game_window_ui_tests
        tests/tst_game_window_ui.cpp
    )
    target_link_libraries(qt_port_game_window_ui_tests
        PRIVATE qt_port_core Qt6::Test
    )

    set_target_properties(qt_port_game_window_ui_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/window_ui_tests"
    )

    deploy_assets(qt_port_game_window_ui_tests)

    add_test(
        NAME qt_port_game_window_ui
        COMMAND qt_port_game_window_ui_tests
    )
    set_tests_properties(qt_port_game_window_ui PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 60
    )

    # Separate executable directory intentionally has no deployed assets.
    add_executable(qt_port_missing_assets_tests tests/tst_minimal_missing_assets.cpp)
    target_link_libraries(qt_port_missing_assets_tests PRIVATE qt_port_core Qt6::Test)
    set_target_properties(qt_port_missing_assets_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/missing_assets_tests"
    )
    add_test(NAME qt_port_missing_assets COMMAND qt_port_missing_assets_tests)
    set_tests_properties(qt_port_missing_assets PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

    # A-03 level controller tests.
    add_executable(qt_port_level_tests tests/tst_level_controller.cpp)
    target_link_libraries(qt_port_level_tests PRIVATE qt_port_game Qt6::Test)

    add_test(NAME qt_port_level_controller COMMAND qt_port_level_tests)
    set_tests_properties(qt_port_level_controller PROPERTIES TIMEOUT 30)

    # C-02 audio service tests.
    add_executable(qt_port_audio_tests tests/tst_audio_service.cpp)
    target_link_libraries(qt_port_audio_tests PRIVATE qt_port_core Qt6::Test)

    # Keep audio test assets separate from the main application's post-build asset copy.
    set_target_properties(qt_port_audio_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/audio_tests"
    )

    deploy_assets(qt_port_audio_tests)

    add_test(NAME qt_port_audio_service COMMAND qt_port_audio_tests)
    set_tests_properties(qt_port_audio_service PROPERTIES TIMEOUT 30)

    # D-02 game session tests.
    add_executable(qt_port_game_tests tests/tst_game_session.cpp)
    target_link_libraries(qt_port_game_tests PRIVATE qt_port_game Qt6::Test)

    add_test(NAME qt_port_game_session COMMAND qt_port_game_tests)
    set_tests_properties(qt_port_game_session PROPERTIES TIMEOUT 30)

    # B-02: offscreen render-only regression tests.
    add_executable(qt_port_renderer_tests tests/tst_game_renderer.cpp)
    target_link_libraries(qt_port_renderer_tests PRIVATE qt_port_core Qt6::Test)
    add_test(NAME qt_port_game_renderer COMMAND qt_port_renderer_tests)
    set_tests_properties(qt_port_game_renderer PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
    if(WIN32)
        foreach(test_target IN ITEMS
            qt_port_tests
            qt_port_input_scene_tests
            qt_port_menu_tests
            qt_port_ui_tests
            qt_port_game_window_ui_tests
            qt_port_missing_assets_tests
            qt_port_level_tests
            qt_port_audio_tests
            qt_port_game_tests
            qt_port_renderer_tests
        )
            add_custom_command(TARGET ${test_target} POST_BUILD
                COMMAND "${CMAKE_COMMAND}"
                    "-Dwindeployqt=$<TARGET_FILE_DIR:Qt6::Core>/windeployqt.exe"
                    "-Ddeploy_mode=$<IF:$<CONFIG:Debug>,--debug,--release>"
                    "-Dtest_exe=$<TARGET_FILE:${test_target}>"
                    "-Doffscreen_plugin=$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
                    "-Doffscreen_name=$<TARGET_FILE_NAME:Qt6::QOffscreenIntegrationPlugin>"
                    "-Dqt_test_dll=$<TARGET_FILE:Qt6::Test>"
                    "-Dqt_test_name=$<TARGET_FILE_NAME:Qt6::Test>"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/deploy_windows_test.cmake"
                VERBATIM
            )
        endforeach()
    endif()
endif()
