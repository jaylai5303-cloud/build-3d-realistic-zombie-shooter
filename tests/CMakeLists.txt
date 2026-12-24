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
    FetchContent_MakeAvailable(Catch2)

    add_executable(checkpoint14_tests ${CP14_CPP_TESTS})
    target_compile_features(checkpoint14_tests PRIVATE cxx_std_20)
    target_link_libraries(checkpoint14_tests PRIVATE Catch2::Catch2WithMain)
    target_include_directories(checkpoint14_tests PRIVATE
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    add_test(NAME checkpoint14.unit COMMAND checkpoint14_tests)
endif()
