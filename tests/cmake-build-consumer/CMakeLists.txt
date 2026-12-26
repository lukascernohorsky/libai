# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.21)
project(libai_build_tree_consumer LANGUAGES C)
# Test a separate project's add_subdirectory integration. Consumer
# includes and linker dependencies must come from the public target.
set(BUILD_TESTING OFF)
add_subdirectory(../.. libai-build)
add_executable(libai_build_consumer ../public_api.c)
set_target_properties(libai_build_consumer PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_definitions(libai_build_consumer PRIVATE LIBAI_TEST_INSTALLED_HEADERS
  "LIBAI_TEST_PACKAGE_VERSION=\"${LIBAI_EXPECTED_VERSION}\"")
target_link_libraries(libai_build_consumer PRIVATE libai::libai)
if(MSVC)
  target_compile_options(libai_build_consumer PRIVATE /UNDEBUG)
else()
  target_compile_options(libai_build_consumer PRIVATE -UNDEBUG)
endif()
enable_testing()
add_test(NAME build-tree-public-api COMMAND libai_build_consumer)
