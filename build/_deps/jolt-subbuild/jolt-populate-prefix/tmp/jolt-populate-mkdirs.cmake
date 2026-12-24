# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file LICENSE.rst or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION ${CMAKE_VERSION}) # this file comes with cmake

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "/vercel/sandbox/repo/build/_deps/jolt-src")
  file(MAKE_DIRECTORY "/vercel/sandbox/repo/build/_deps/jolt-src")
endif()
file(MAKE_DIRECTORY
  "/vercel/sandbox/repo/build/_deps/jolt-build"
  "/vercel/sandbox/repo/build/_deps/jolt-subbuild/jolt-populate-prefix"
  "/vercel/sandbox/repo/build/_deps/jolt-subbuild/jolt-populate-prefix/tmp"
  "/vercel/sandbox/repo/build/_deps/jolt-subbuild/jolt-populate-prefix/src/jolt-populate-stamp"
  "/vercel/sandbox/repo/build/_deps/jolt-subbuild/jolt-populate-prefix/src"
  "/vercel/sandbox/repo/build/_deps/jolt-subbuild/jolt-populate-prefix/src/jolt-populate-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/vercel/sandbox/repo/build/_deps/jolt-subbuild/jolt-populate-prefix/src/jolt-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/vercel/sandbox/repo/build/_deps/jolt-subbuild/jolt-populate-prefix/src/jolt-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
