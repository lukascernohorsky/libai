# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.21)
project(libai_installed_consumer LANGUAGES C)

# Intentionally use only the installed package, never source include paths.
if(DEFINED LIBAI_REQUIRED_VERSION)
  find_package(libai "${LIBAI_REQUIRED_VERSION}" EXACT CONFIG REQUIRED)
else()
  find_package(libai CONFIG REQUIRED)
endif()
add_executable(libai_consumer ../public_api.c)
set_target_properties(libai_consumer PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_definitions(libai_consumer PRIVATE LIBAI_TEST_INSTALLED_HEADERS
  "LIBAI_TEST_PACKAGE_VERSION=\"${libai_VERSION}\"")
target_link_libraries(libai_consumer PRIVATE libai::libai)
if(MSVC)
  target_compile_options(libai_consumer PRIVATE /UNDEBUG)
else()
  target_compile_options(libai_consumer PRIVATE -UNDEBUG)
endif()
enable_testing()
add_test(NAME installed-public-api COMMAND libai_consumer)
