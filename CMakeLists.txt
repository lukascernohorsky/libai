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
# Check the effective C preprocessor version against the exact package
# metadata in a normal production translation unit, including cross builds.
target_compile_definitions(libai PRIVATE
  "LIBAI_EXPECT_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}"
  "LIBAI_EXPECT_VERSION_MINOR=${PROJECT_VERSION_MINOR}"
  "LIBAI_EXPECT_VERSION_PATCH=${PROJECT_VERSION_PATCH}")
if(MSVC)
  target_compile_options(libai PRIVATE /W4)
else()
  target_compile_options(libai PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Both the source-tree short header names and the installed namespace are
# available to build-tree consumers. Copies are regenerated when headers
# change; installed headers still come directly from the source.
file(GLOB headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
set(header_copy_dir "${CMAKE_CURRENT_BINARY_DIR}/include/libai")
set(header_copy_manifest "${CMAKE_CURRENT_BINARY_DIR}/libai-generated-headers.txt")
set(header_names "")
foreach(header IN LISTS headers)
  get_filename_component(name "${header}" NAME)
  list(APPEND header_names "${name}")
endforeach()
# Only remove previously managed copies, never arbitrary contents of the
# build-tree include directory. Reject malformed or redirected metadata.
if(IS_SYMLINK "${header_copy_dir}" OR IS_SYMLINK "${header_copy_manifest}")
  message(FATAL_ERROR "Generated libai header metadata must not be a symlink")
endif()
if(EXISTS "${header_copy_manifest}")
  file(STRINGS "${header_copy_manifest}" old_header_names)
  foreach(name IN LISTS old_header_names)
    if(NOT name MATCHES "^[A-Za-z0-9_][A-Za-z0-9_.-]*[.]h$")
      message(FATAL_ERROR "Invalid generated libai header inventory entry")
    endif()
  endforeach()
  foreach(name IN LISTS old_header_names)
    if(NOT name IN_LIST header_names)
      set(stale "${header_copy_dir}/${name}")
      if(IS_DIRECTORY "${stale}" OR IS_SYMLINK "${stale}")
        message(FATAL_ERROR "Unexpected generated header type: ${stale}")
      endif()
      file(REMOVE "${stale}")
    endif()
  endforeach()
endif()
foreach(header IN LISTS headers)
  get_filename_component(name "${header}" NAME)
  set(copy "${header_copy_dir}/${name}")
  if(IS_SYMLINK "${copy}" OR IS_DIRECTORY "${copy}")
    message(FATAL_ERROR "Unexpected generated header type: ${copy}")
  endif()
  configure_file("${header}" "${copy}" COPYONLY)
endforeach()
string(REPLACE ";" "\n" header_inventory "${header_names}")
file(WRITE "${header_copy_manifest}" "${header_inventory}\n")
target_include_directories(libai PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>"
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/libai>")

# An embedded libai target should not install files or constrain the
# parent project's installation layout unless explicitly requested.
option(LIBAI_INSTALL "Install the libai archive, headers and package metadata" ${PROJECT_IS_TOP_LEVEL})
if(LIBAI_INSTALL)
  # GNUInstallDirs is shared with the parent cache. An embedded library
  # must not overwrite the parent's documentation or LICENSE.
  set(LIBAI_INSTALL_DOCDIR "" CACHE STRING "libai documentation directory; empty selects the default")
  if(NOT LIBAI_INSTALL_DOCDIR STREQUAL "")
    set(libai_docdir "${LIBAI_INSTALL_DOCDIR}")
    set(libai_docdir_setting LIBAI_INSTALL_DOCDIR)
  elseif(PROJECT_IS_TOP_LEVEL)
    set(libai_docdir "${CMAKE_INSTALL_DOCDIR}")
    set(libai_docdir_setting CMAKE_INSTALL_DOCDIR)
  else()
    set(libai_docdir "${CMAKE_INSTALL_DATAROOTDIR}/doc/libai")
    set(libai_docdir_setting CMAKE_INSTALL_DATAROOTDIR)
  endif()
  # Relative destinations keep both package descriptions relocatable. Compute
  # pcfiledir's path back to the prefix even for a nested/multiarch libdir.
  foreach(dir CMAKE_INSTALL_LIBDIR CMAKE_INSTALL_INCLUDEDIR libai_docdir)
    if(NOT "${${dir}}" MATCHES "^[A-Za-z0-9._-]+(/[A-Za-z0-9._-]+)*$" OR
        "${${dir}}" MATCHES "(^|/)\\.\\.?(/|$)")
      if(dir STREQUAL "libai_docdir")
        message(FATAL_ERROR "${libai_docdir_setting} must be a simple nonempty relative path within the install prefix")
      endif()
      message(FATAL_ERROR "${dir} must be a simple nonempty relative path within the install prefix")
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
  # Never stage live headers with an archive built from older source inputs.
  # The private definition forces a real rebuild even for a reconfigure
  # after an edit whose timestamp was preserved.
  include(cmake/BuildInputs.cmake)
  libai_build_inputs("${CMAKE_CURRENT_SOURCE_DIR}" libai_input_fingerprint)
  file(GLOB libai_input_files CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/*.cmake" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/*.in")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${libai_input_files} "${CMAKE_CURRENT_SOURCE_DIR}/libai.pc.in"
    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
  target_compile_definitions(libai PRIVATE "LIBAI_BUILD_INPUTS=${libai_input_fingerprint}")
  include(cmake/CompileConfiguration.cmake)
  libai_configure_compile_receipt(libai libai_compile_receipt libai_compile_identity)
  configure_file(cmake/BuildInputs.cmake "${CMAKE_CURRENT_BINARY_DIR}/libai-build-inputs.cmake" COPYONLY)
  set(libai_input_checker "${CMAKE_CURRENT_BINARY_DIR}/libai-build-inputs.cmake")
  add_custom_command(TARGET libai POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
      "-DLIBAI_CHECK_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
      "-DLIBAI_CHECK_EXPECTED=${libai_input_fingerprint}"
      "-DLIBAI_CHECK_ARCHIVE=$<TARGET_FILE:libai>"
      "-DLIBAI_CHECK_CONFIGURATION=${libai_compile_receipt}"
      "-DLIBAI_CHECK_CONFIGURATION_EXPECTED=${libai_compile_identity}"
      -DLIBAI_RECORD_BUILD=ON -P "${libai_input_checker}"
    VERBATIM)
  # Bind the three generated package files to this actual configuration.
  # Check them before the first installation rule writes any destination.
  set(libai_metadata_checks "")
  foreach(name libai.pc libaiConfig.cmake libaiConfigVersion.cmake)
    set(metadata "${CMAKE_CURRENT_BINARY_DIR}/${name}")
    file(SHA256 "${metadata}" metadata_digest)
    string(APPEND libai_metadata_checks
      "libai_check_package_metadata([==[${metadata}]==] ${metadata_digest})\n")
  endforeach()
  # This is deliberately the first libai installation rule, including for
  # direct, DESTDIR, embedded opt-in and multi-configuration installations.
  install(CODE "
set(LIBAI_CHECK_ROOT [==[${CMAKE_CURRENT_SOURCE_DIR}]==])
set(LIBAI_CHECK_EXPECTED ${libai_input_fingerprint})
set(LIBAI_CHECK_ARCHIVE [==[$<TARGET_FILE:libai>]==])
set(LIBAI_CHECK_CONFIGURATION [==[${libai_compile_receipt}]==])
set(LIBAI_CHECK_CONFIGURATION_EXPECTED ${libai_compile_identity})
set(LIBAI_RECORD_BUILD OFF)
include([==[${libai_input_checker}]==])
${libai_metadata_checks}libai_check_installed_headers([==[${CMAKE_CURRENT_SOURCE_DIR}]==] \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_INCLUDEDIR}/libai\")")
  install(TARGETS libai EXPORT libaiTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
  install(FILES ${headers} DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/libai")
  install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" DESTINATION "${libai_docdir}")
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libai.pc"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
  install(EXPORT libaiTargets NAMESPACE libai:: DESTINATION "${package_dir}")
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libaiConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/libaiConfigVersion.cmake" DESTINATION "${package_dir}")

endif()

# Standalone builds retain the conventional BUILD_TESTING switch. A
# parent's BUILD_TESTING must not enable dependency tests (or require Tcl
# in an otherwise library-only cross build). A namespaced AUTO/ON/OFF
# setting supports explicit opt-in and follows standalone toggles.
set(LIBAI_BUILD_TESTING "AUTO" CACHE STRING "libai native tests: AUTO, ON or OFF")
set_property(CACHE LIBAI_BUILD_TESTING PROPERTY STRINGS AUTO ON OFF)
if(PROJECT_IS_TOP_LEVEL)
  option(BUILD_TESTING "Build and run the native libai tests" OFF)
endif()
if(LIBAI_BUILD_TESTING STREQUAL "AUTO")
  set(libai_testing_enabled OFF)
  if(PROJECT_IS_TOP_LEVEL AND BUILD_TESTING)
    set(libai_testing_enabled ON)
  endif()
elseif(LIBAI_BUILD_TESTING STREQUAL "ON")
  set(libai_testing_enabled ON)
elseif(LIBAI_BUILD_TESTING STREQUAL "OFF")
  set(libai_testing_enabled OFF)
else()
  message(FATAL_ERROR "LIBAI_BUILD_TESTING must be AUTO, ON or OFF")
endif()
# Regenerate an empty CTest manifest in standalone builds when tests
# are switched off; otherwise a previous ON configure leaves stale tests.
if(PROJECT_IS_TOP_LEVEL)
  enable_testing()
endif()
# The optional native suite needs Tcl; a library-only configure does not.
if(libai_testing_enabled)
  if(CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "Native libai tests require a native build; use LIBAI_BUILD_TESTING=OFF for cross compilation")
  endif()
  find_program(LIBAI_TCLSH NAMES tclsh tclsh9.1 tclsh9.0 tclsh8.6 REQUIRED)
  execute_process(COMMAND "${LIBAI_TCLSH}" "${CMAKE_CURRENT_SOURCE_DIR}/ci/check-native-host.tcl"
    RESULT_VARIABLE host_result)
  if(NOT host_result EQUAL 0)
    message(FATAL_ERROR "Native test host qualification failed")
  endif()
  enable_testing()
  # CMake target names are global to the entire build tree. Preserve
  # standalone names, but reserve a libai namespace when embedded.
  set(libai_test_target_prefix "test_")
  set(libai_test_name_prefix "native-")
  if(NOT PROJECT_IS_TOP_LEVEL)
    set(libai_test_target_prefix "libai_test_")
    set(libai_test_name_prefix "libai-native-")
  endif()
  file(GLOB test_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.c")
  foreach(source IN LISTS test_sources)
    get_filename_component(name "${source}" NAME_WE)
    set(target "${libai_test_target_prefix}${name}")
    add_executable("${target}" "${source}")
    target_link_libraries("${target}" PRIVATE libai)
    set_target_properties("${target}" PROPERTIES
      OUTPUT_NAME "test_${name}"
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
    if(name MATCHES "^(http|ollama_tags|ollama_runtime|ollama_model_context|ollama_chat|ollama_stream|llama_provider|provider_text_metadata|sampling_options|response_format|stop_sequences|provider_completion_metadata|completion_cache_details)$")
      add_test(NAME "${libai_test_name_prefix}${name}"
        COMMAND "${LIBAI_TCLSH}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_fixture.tcl"
                "$<TARGET_FILE:${target}>")
    else()
      add_test(NAME "${libai_test_name_prefix}${name}"
        COMMAND "${LIBAI_TCLSH}" "${CMAKE_CURRENT_SOURCE_DIR}/ci/run-native-gated.tcl"
                "$<TARGET_FILE:${target}>")
    endif()
  endforeach()
  add_test(NAME "${libai_test_name_prefix}tcl" COMMAND "${LIBAI_TCLSH}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/native.test")
  set_tests_properties("${libai_test_name_prefix}tcl" PROPERTIES ENVIRONMENT
    "LIBAI_BUILD_DIR=$<TARGET_FILE_DIR:${libai_test_target_prefix}public_api>;LIBAI_TEST_CMAKE=${CMAKE_COMMAND}")
endif()
