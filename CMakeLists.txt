cmake_minimum_required(VERSION 3.15)
project(DND-App VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DND_BUILD_APP "Build the GUI application (requires GLFW + OpenGL)" ON)
option(DND_BUILD_TESTS "Build the unit tests" ON)

function(dnd_set_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
        target_compile_options(${target} PRIVATE /W4)
    endif()
endfunction()

# 1. CORE LIBRARY (pure logic, no GUI dependencies)
add_library(dnd_core STATIC
    src/core/config.cpp
    src/core/dc.cpp
    src/core/ability_scores.cpp
    src/core/spells.cpp
    src/core/names.cpp
    src/core/encounter.cpp
)
target_include_directories(dnd_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(dnd_core PUBLIC DND_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
dnd_set_warnings(dnd_core)

# 2. GUI APPLICATION
if(DND_BUILD_APP)
    find_package(OpenGL REQUIRED)
    find_package(glfw3 REQUIRED)

    set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui)
    add_library(imgui STATIC
        ${IMGUI_DIR}/imgui.cpp
        ${IMGUI_DIR}/imgui_draw.cpp
        ${IMGUI_DIR}/imgui_tables.cpp
        ${IMGUI_DIR}/imgui_widgets.cpp
        ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
        ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
        ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp
    )
    target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
    target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

    add_executable(${PROJECT_NAME}
        src/main.cpp
        src/ui/application.cpp
        src/ui/dc_window.cpp
        src/ui/ability_window.cpp
        src/ui/spell_window.cpp
        src/ui/name_window.cpp
        src/ui/encounter_window.cpp
    )
    target_link_libraries(${PROJECT_NAME} PRIVATE dnd_core imgui)
    dnd_set_warnings(${PROJECT_NAME})
endif()

# 3. TESTS
if(DND_BUILD_TESTS)
    enable_testing()
    add_executable(dnd_tests
        tests/test.cpp
        tests/test_core.cpp
        tests/test_dc.cpp
        tests/test_ability_scores.cpp
        tests/test_spells.cpp
        tests/test_names.cpp
        tests/test_encounter.cpp
    )
    target_link_libraries(dnd_tests PRIVATE dnd_core)
    dnd_set_warnings(dnd_tests)
    add_test(NAME dnd_tests COMMAND dnd_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
