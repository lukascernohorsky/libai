# SPDX-License-Identifier: Apache-2.0
# Hash configure-time compiler settings independently of installation layout.
# Each value is hashed separately, so flags with separators remain distinct.
function(libai_compile_configuration configuration output)
  string(TOUPPER "${configuration}" upper)
  set(settings
    CMAKE_C_COMPILER CMAKE_C_COMPILER_ID CMAKE_C_COMPILER_VERSION
    CMAKE_C_COMPILER_TARGET CMAKE_C_COMPILER_EXTERNAL_TOOLCHAIN
    CMAKE_C_COMPILER_LAUNCHER CMAKE_C_FLAGS CMAKE_C_FLAGS_${upper}
    CMAKE_C_STANDARD CMAKE_C_STANDARD_REQUIRED CMAKE_C_EXTENSIONS
    CMAKE_C_BYTE_ORDER CMAKE_SIZEOF_VOID_P CMAKE_SYSTEM_NAME
    CMAKE_SYSTEM_PROCESSOR CMAKE_SYSTEM_VERSION CMAKE_SYSROOT
    CMAKE_SYSROOT_COMPILE CMAKE_OSX_ARCHITECTURES
    CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_OSX_SYSROOT
    CMAKE_POSITION_INDEPENDENT_CODE CMAKE_INTERPROCEDURAL_OPTIMIZATION
    CMAKE_INTERPROCEDURAL_OPTIMIZATION_${upper}
    CMAKE_MSVC_RUNTIME_LIBRARY CMAKE_GENERATOR CMAKE_GENERATOR_PLATFORM
    CMAKE_GENERATOR_TOOLSET)
  set(inventory "configuration=${configuration}\n")
  foreach(key IN LISTS settings)
    string(SHA256 value "${${key}}")
    string(APPEND inventory "${key}=${value}\n")
  endforeach()
  string(SHA256 fingerprint "${inventory}")
  set(${output} "${fingerprint}" PARENT_SCOPE)
endfunction()

# CMake's evaluated build properties also capture target/dependency usage
# requirements and parent target configuration. Generate one receipt input
# for each actual configuration; no install-prefix/layout values participate.
function(libai_configure_compile_receipt target output identity)
  if(CMAKE_CONFIGURATION_TYPES)
    set(fingerprint_expression "")
    foreach(configuration IN LISTS CMAKE_CONFIGURATION_TYPES)
      libai_compile_configuration("${configuration}" fingerprint)
      string(APPEND fingerprint_expression "$<$<CONFIG:${configuration}>:${fingerprint}>")
    endforeach()
  else()
    libai_compile_configuration("${CMAKE_BUILD_TYPE}" fingerprint_expression)
  endif()
  # A configuration selection/flags change must dirty the real object rules
  # even when the previous archive's timestamp is newer than its sources.
  target_compile_definitions(${target} PRIVATE "LIBAI_BUILD_CONFIGURATION=${fingerprint_expression}")
  set(path "${CMAKE_CURRENT_BINARY_DIR}/libai-compile-$<CONFIG>.txt")
  set(content "format=1\nconfiguration=$<CONFIG>\nsettings=${fingerprint_expression}\n")
  foreach(property IN ITEMS COMPILE_FLAGS COMPILE_OPTIONS COMPILE_DEFINITIONS INCLUDE_DIRECTORIES
      COMPILE_FEATURES C_STANDARD C_STANDARD_REQUIRED C_EXTENSIONS C_COMPILER_LAUNCHER C_VISIBILITY_PRESET
      POSITION_INDEPENDENT_CODE INTERPROCEDURAL_OPTIMIZATION MSVC_RUNTIME_LIBRARY)
    string(APPEND content "${property}=$<TARGET_GENEX_EVAL:${target},$<TARGET_PROPERTY:${target},${property}>>\n")
  endforeach()
  file(GENERATE OUTPUT "${path}" CONTENT "${content}" TARGET ${target})
  set(${output} "${path}" PARENT_SCOPE)
  set(${identity} "${fingerprint_expression}" PARENT_SCOPE)
endfunction()
