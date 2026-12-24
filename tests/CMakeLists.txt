find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)

add_test(
    NAME checkpoint14.python
    COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s "${CMAKE_CURRENT_SOURCE_DIR}"
        -p "test_*.py"
        -v
)
set_tests_properties(checkpoint14.python PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1;CP14_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
)

add_test(
    NAME checkpoint14.manifest
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/import_assets.py"
        --root "${CMAKE_SOURCE_DIR}" --validate --json
)
set_tests_properties(checkpoint14.manifest PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1"
)

file(GLOB CP14_CPP_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

if(CP14_CPP_TESTS)
    FetchContent_MakeAvailable(Catch2 glm jolt)

    add_executable(checkpoint14_tests
        ${CP14_CPP_TESTS}
        "${CMAKE_SOURCE_DIR}/src/game/game.cpp"
        "${CMAKE_SOURCE_DIR}/src/game/player.cpp"
        "${CMAKE_SOURCE_DIR}/src/game/weapons.cpp"
        "${CMAKE_SOURCE_DIR}/src/game/zombies.cpp"
        "${CMAKE_SOURCE_DIR}/src/game/waves.cpp"
        "${CMAKE_SOURCE_DIR}/src/world/checkpoint14.cpp"
        "${CMAKE_SOURCE_DIR}/src/platform/physics.cpp"
    )
    target_compile_features(checkpoint14_tests PRIVATE cxx_std_20)
    target_compile_definitions(checkpoint14_tests PRIVATE GLM_FORCE_RADIANS GLM_FORCE_DEPTH_ZERO_TO_ONE)
    target_link_libraries(checkpoint14_tests PRIVATE Catch2::Catch2WithMain glm::glm Jolt)
    target_include_directories(checkpoint14_tests PRIVATE
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${jolt_SOURCE_DIR}"
    )
    if(MSVC)
        target_compile_options(checkpoint14_tests PRIVATE /W4 /permissive- /Zc:preprocessor)
    else()
        target_compile_options(checkpoint14_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME checkpoint14.unit COMMAND checkpoint14_tests)
endif()

if(UNIX AND NOT APPLE AND TARGET checkpoint14)
    add_test(NAME checkpoint14.headless COMMAND checkpoint14)
    set_tests_properties(checkpoint14.headless PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        ENVIRONMENT "DISPLAY="
        TIMEOUT 30
    )
endif()
