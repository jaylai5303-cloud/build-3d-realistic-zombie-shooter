# CMake generated Testfile for 
# Source directory: /vercel/sandbox/repo/tests
# Build directory: /vercel/sandbox/repo/build/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("checkpoint14.python" "/vercel/sandbox/.venv/bin/python3.11" "-m" "unittest" "discover" "-s" "/vercel/sandbox/repo/tests" "-p" "test_*.py" "-v")
set_tests_properties("checkpoint14.python" PROPERTIES  ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1;CP14_SOURCE_DIR=/vercel/sandbox/repo" WORKING_DIRECTORY "/vercel/sandbox/repo" _CMAKE_TEST_BUILD_DEPENDS "" _BACKTRACE_TRIPLES "/vercel/sandbox/repo/tests/CMakeLists.txt;3;add_test;/vercel/sandbox/repo/tests/CMakeLists.txt;0;")
add_test("checkpoint14.manifest" "/vercel/sandbox/.venv/bin/python3.11" "/vercel/sandbox/repo/tools/import_assets.py" "--root" "/vercel/sandbox/repo" "--validate" "--json")
set_tests_properties("checkpoint14.manifest" PROPERTIES  ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1" WORKING_DIRECTORY "/vercel/sandbox/repo" _CMAKE_TEST_BUILD_DEPENDS "" _BACKTRACE_TRIPLES "/vercel/sandbox/repo/tests/CMakeLists.txt;15;add_test;/vercel/sandbox/repo/tests/CMakeLists.txt;0;")
add_test("checkpoint14.unit" "/vercel/sandbox/repo/build/bin/checkpoint14_tests")
set_tests_properties("checkpoint14.unit" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "/vercel/sandbox/repo/build/bin/checkpoint14_tests" _BACKTRACE_TRIPLES "/vercel/sandbox/repo/tests/CMakeLists.txt;53;add_test;/vercel/sandbox/repo/tests/CMakeLists.txt;0;")
add_test("checkpoint14.headless" "/vercel/sandbox/repo/build/bin/checkpoint14")
set_tests_properties("checkpoint14.headless" PROPERTIES  ENVIRONMENT "DISPLAY=" TIMEOUT "30" WORKING_DIRECTORY "/vercel/sandbox/repo" _CMAKE_TEST_BUILD_DEPENDS "/vercel/sandbox/repo/build/bin/checkpoint14" _BACKTRACE_TRIPLES "/vercel/sandbox/repo/tests/CMakeLists.txt;57;add_test;/vercel/sandbox/repo/tests/CMakeLists.txt;0;")
subdirs("../_deps/catch2-build")
