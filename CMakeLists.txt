# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.21)

# The public version header is authoritative for both build systems.
include(cmake/ApiVersion.cmake)
libai_read_api_version("${CMAKE_CURRENT_SOURCE_DIR}/src/version.h" libai_version)
project(libai VERSION "${libai_version}" LANGUAGES C)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# The native static library uses the system libcurl URL API.
find_package(CURL 7.62 REQUIRED)
add_library(libai STATIC
  src/http.c src/provider.c src/chat_request.c src/json.c src/ndjson.c
  src/sse.c src/ollama_json.c src/ollama_request.c src/ollama_tags.c
  src/llama_json.c src/llama_provider.c)
add_library(libai::libai ALIAS libai)
set_target_properties(libai PROPERTIES OUTPUT_NAME ai)
target_compile_features(libai PUBLIC c_std_17)
target_link_libraries(libai PUBLIC CURL::libcurl)
if(MSVC)
  target_compile_options(libai PRIVATE /W4)
else()
  target_compile_options(libai PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Both the source-tree short header names and the installed namespace are
# available to build-tree consumers. Copies are regenerated when headers
# change; installed headers still come directly from the source.
file(GLOB headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
foreach(header IN LISTS headers)
  get_filename_component(name "${header}" NAME)
  configure_file("${header}" "${CMAKE_CURRENT_BINARY_DIR}/include/libai/${name}" COPYONLY)
endforeach()
target_include_directories(libai PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>"
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/libai>")

# Relative destinations keep both package descriptions relocatable. Compute
# pcfiledir's path back to the prefix even for a nested/multiarch libdir.
foreach(dir CMAKE_INSTALL_LIBDIR CMAKE_INSTALL_INCLUDEDIR CMAKE_INSTALL_DOCDIR)
  if(IS_ABSOLUTE "${${dir}}" OR "${${dir}}" STREQUAL "" OR
      "${${dir}}" MATCHES "(^|/)\\.\\.(/|$)")
    message(FATAL_ERROR "${dir} must be a nonempty relative path within the install prefix")
  endif()
endforeach()
set(LIBAI_VERSION "${PROJECT_VERSION}")
set(LIBAI_INSTALL_LIBDIR "${CMAKE_INSTALL_LIBDIR}")
set(LIBAI_INSTALL_INCLUDEDIR "${CMAKE_INSTALL_INCLUDEDIR}")
set(prefix_root "${CMAKE_CURRENT_BINARY_DIR}/_prefix")
file(RELATIVE_PATH LIBAI_PC_PREFIX_REL
  "${prefix_root}/${CMAKE_INSTALL_LIBDIR}/pkgconfig" "${prefix_root}")
configure_file(libai.pc.in "${CMAKE_CURRENT_BINARY_DIR}/libai.pc" @ONLY)
set(package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/libai")
configure_package_config_file(cmake/libaiConfig.cmake.in
  "${CMAKE_CURRENT_BINARY_DIR}/libaiConfig.cmake"
  INSTALL_DESTINATION "${package_dir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/libaiConfigVersion.cmake"
  VERSION "${PROJECT_VERSION}" COMPATIBILITY ExactVersion)
install(TARGETS libai EXPORT libaiTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(FILES ${headers} DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/libai")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" DESTINATION "${CMAKE_INSTALL_DOCDIR}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libai.pc"
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
install(EXPORT libaiTargets NAMESPACE libai:: DESTINATION "${package_dir}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libaiConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/libaiConfigVersion.cmake" DESTINATION "${package_dir}")

# The optional native suite needs Tcl; a library-only configure does not.
option(BUILD_TESTING "Build and run the native libai tests" OFF)
if(BUILD_TESTING)
  if(CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "Native libai tests require a native build; use BUILD_TESTING=OFF for cross compilation")
  endif()
  find_program(LIBAI_TCLSH NAMES tclsh tclsh9.1 tclsh9.0 tclsh8.6 REQUIRED)
  execute_process(COMMAND "${LIBAI_TCLSH}" "${CMAKE_CURRENT_SOURCE_DIR}/ci/check-native-host.tcl"
    RESULT_VARIABLE host_result)
  if(NOT host_result EQUAL 0)
    message(FATAL_ERROR "Native test host qualification failed")
  endif()
  enable_testing()
  file(GLOB test_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.c")
  foreach(source IN LISTS test_sources)
    get_filename_component(name "${source}" NAME_WE)
    set(target "test_${name}")
    add_executable("${target}" "${source}")
    target_link_libraries("${target}" PRIVATE libai)
    set_target_properties("${target}" PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native-tests")
    if(MSVC)
      target_compile_options("${target}" PRIVATE /UNDEBUG)
    else()
      target_compile_options("${target}" PRIVATE -UNDEBUG)
    endif()
    if(name STREQUAL "public_api")
      target_compile_definitions("${target}" PRIVATE LIBAI_TEST_INSTALLED_HEADERS
        "LIBAI_TEST_PACKAGE_VERSION=\"${PROJECT_VERSION}\"")
    endif()
    if(name MATCHES "^(http|ollama_tags|ollama_chat|ollama_stream|llama_provider)$")
      add_test(NAME "native-${name}"
        COMMAND "${LIBAI_TCLSH}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_fixture.tcl"
                "$<TARGET_FILE:${target}>")
    else()
      add_test(NAME "native-${name}" COMMAND "$<TARGET_FILE:${target}>")
    endif()
  endforeach()
  add_test(NAME native-tcl COMMAND "${LIBAI_TCLSH}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/native.test")
  set_tests_properties(native-tcl PROPERTIES ENVIRONMENT
    "LIBAI_BUILD_DIR=$<TARGET_FILE_DIR:test_public_api>;LIBAI_TEST_CMAKE=${CMAKE_COMMAND}")
endif()
