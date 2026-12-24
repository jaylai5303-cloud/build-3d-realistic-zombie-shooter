cmake_minimum_required(VERSION 3.24)

project(Checkpoint14 VERSION 0.1.0 LANGUAGES C CXX)

include(CTest)
include(FetchContent)

option(CHECKPOINT14_BUILD_TESTS "Register manifest and shell checks with CTest" ON)
option(CHECKPOINT14_ENABLE_SANITIZERS "Build gameplay with address and undefined-behaviour sanitizers" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(EMSCRIPTEN)
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    endif()
    set(CMAKE_EXECUTABLE_SUFFIX "")
endif()

# ---------------------------------------------------------------------------
# Pinned dependencies. Declarations are inert until a target needs the tool.
# ---------------------------------------------------------------------------

set(CP14_RAYLIB_VERSION "6.0")
set(CP14_GLM_VERSION "1.0.3")
set(CP14_JOLT_VERSION "v5.7.0")
set(CP14_CATCH2_VERSION "v3.16.1")

set(RAYLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(RAYLIB_BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(RAYLIB_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(RAYLIB_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)

set(JPH_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(JPH_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(JPH_BUILD_VIEWER OFF CACHE BOOL "" FORCE)
set(JPH_USE_AVX2 OFF CACHE BOOL "" FORCE)
set(JPH_USE_AVX512 OFF CACHE BOOL "" FORCE)

set(CATCH_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    raylib
    URL "https://github.com/raysan5/raylib/archive/refs/tags/${CP14_RAYLIB_VERSION}.tar.gz"
    URL_HASH "SHA256=2b3ee1e2120c7a0796b33062c7e9a694dd8a8caa56a96319ac8c8ecf54a90d0b"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM
)
FetchContent_Declare(
    glm
    URL "https://github.com/g-truc/glm/archive/refs/tags/${CP14_GLM_VERSION}.tar.gz"
    URL_HASH "SHA256=6775e47231a446fd086d660ecc18bcd076531cfedd912fbd66e576b118607001"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM
)
FetchContent_Declare(
    jolt
    URL "https://github.com/jrouwe/JoltPhysics/archive/refs/tags/${CP14_JOLT_VERSION}.tar.gz"
    URL_HASH "SHA256=9a0a405f2375dc4bd9f72486c56e1cbc7794c6a62e42fc48fadea45dfc93dacc"
    SOURCE_SUBDIR Build
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM
)
FetchContent_Declare(
    Catch2
    URL "https://github.com/catchorg/Catch2/archive/refs/tags/${CP14_CATCH2_VERSION}.tar.gz"
    URL_HASH "SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM
)

# ---------------------------------------------------------------------------
# Game target
# ---------------------------------------------------------------------------

file(GLOB_RECURSE CP14_GAME_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
)
list(SORT CP14_GAME_SOURCES)

if(CP14_GAME_SOURCES)
    FetchContent_MakeAvailable(raylib glm jolt)

    # Embed GLSL sources from shaders/ as C++ strings so the binary carries one copy
    # of each shader on desktop and web (no runtime file lookup needed).
    set(CP14_SHADER_FILES
        pbr.vs pbr.fs shadow.vs shadow.fs rain.vs rain.fs post.vs post.fs
    )
    set(CP14_SHADER_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/cp14_shader_sources.h")
    file(WRITE "${CP14_SHADER_HEADER}" "// Generated from shaders/ by CMake. Do not edit.\n#pragma once\n")
    if(EMSCRIPTEN)
        set(CP14_GLSL_HEADER "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n")
    else()
        set(CP14_GLSL_HEADER "#version 330\n")
    endif()
    foreach(CP14_SHADER IN LISTS CP14_SHADER_FILES)
        set(CP14_SHADER_PATH "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${CP14_SHADER}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CP14_SHADER_PATH}")
        file(READ "${CP14_SHADER_PATH}" CP14_SHADER_SOURCE)
        string(TOUPPER "${CP14_SHADER}" CP14_SHADER_SYMBOL)
        string(REPLACE "." "_" CP14_SHADER_SYMBOL "${CP14_SHADER_SYMBOL}")
        file(APPEND "${CP14_SHADER_HEADER}" "inline constexpr const char* kShader_${CP14_SHADER_SYMBOL} = R\"GLSL(${CP14_GLSL_HEADER}${CP14_SHADER_SOURCE})GLSL\";\n")
    endforeach()

    add_executable(checkpoint14 ${CP14_GAME_SOURCES})
    target_include_directories(checkpoint14 PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
        "${jolt_SOURCE_DIR}"
        "${glm_SOURCE_DIR}"
    )
    target_compile_features(checkpoint14 PRIVATE cxx_std_20)
    target_link_libraries(checkpoint14 PRIVATE raylib glm::glm Jolt)
    target_compile_definitions(checkpoint14 PRIVATE
        GLM_FORCE_RADIANS
        GLM_FORCE_DEPTH_ZERO_TO_ONE
        CP14_BUILD_WEB=$<BOOL:${EMSCRIPTEN}>
    )

    if(MSVC)
        target_compile_options(checkpoint14 PRIVATE /W4 /permissive- /Zc:preprocessor)
    else()
        target_compile_options(checkpoint14 PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(CHECKPOINT14_ENABLE_SANITIZERS AND NOT EMSCRIPTEN AND NOT MSVC)
        target_compile_options(checkpoint14 PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(checkpoint14 PRIVATE -fsanitize=address,undefined)
    endif()

    if(EMSCRIPTEN)
        set_target_properties(checkpoint14 PROPERTIES
            OUTPUT_NAME "index"
            SUFFIX ".html"
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist/web"
        )
        target_link_options(checkpoint14 PRIVATE
            "-sUSE_GLFW=3"
            "-sUSE_WEBGL2=1"
            "-sMIN_WEBGL_VERSION=2"
            "-sMAX_WEBGL_VERSION=2"
            "-sFULL_ES3=1"
            "-sALLOW_MEMORY_GROWTH=1"
            "-sINITIAL_MEMORY=134217728"
            "-sSTACK_SIZE=1048576"
            "-sFORCE_FILESYSTEM=1"
            "-sEXPORT_NAME=Checkpoint14"
            "-sEXPORTED_RUNTIME_METHODS=ccall,cwrap,UTF8ToString,HEAPF32"
            "--preload-file=${CMAKE_CURRENT_SOURCE_DIR}/assets@/assets"
            "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
            "$<$<CONFIG:Debug>:-sASSERTIONS=2>"
        )
        add_custom_command(TARGET checkpoint14 POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/dist/web"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/web/theme.css"
                "${CMAKE_BINARY_DIR}/dist/web/theme.css"
            COMMENT "Copying the shared web theme into dist/web"
            VERBATIM
        )
    else()
        set_target_properties(checkpoint14 PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
        )
        if(APPLE)
            set_target_properties(checkpoint14 PROPERTIES MACOSX_BUNDLE TRUE)
            set_target_properties(checkpoint14 PROPERTIES
                MACOSX_BUNDLE_BUNDLE_NAME "Checkpoint 14"
                MACOSX_BUNDLE_GUI_IDENTIFIER "com.checkpoint14.game"
            )
        endif()
        if(UNIX AND NOT APPLE)
            target_link_libraries(checkpoint14 PRIVATE m)
        endif()
    endif()

    install(TARGETS checkpoint14 RUNTIME DESTINATION .)
else()
    message(WARNING
        "No gameplay sources found under src/ (expected src/main.cpp). "
        "The checkpoint14 executable is not defined yet; manifest and web-shell checks still configure. "
        "Add the Phase 3+ sources and reconfigure to build the native or Emscripten target."
    )
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

if(CHECKPOINT14_BUILD_TESTS)
    add_subdirectory(tests)
endif()
