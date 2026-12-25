# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.21)
include("${CMAKE_CURRENT_LIST_DIR}/ApiVersion.cmake")
if(NOT DEFINED LIBAI_VERSION_HEADER OR NOT DEFINED LIBAI_VERSION_OUTPUT)
  message(FATAL_ERROR "Supply the version header and output path")
endif()
libai_read_api_version("${LIBAI_VERSION_HEADER}" version)
file(WRITE "${LIBAI_VERSION_OUTPUT}" "${version}\n")
