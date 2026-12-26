# SPDX-License-Identifier: Apache-2.0
function(libai_read_api_version header output)
  foreach(part MAJOR MINOR PATCH)
    file(STRINGS "${header}" definitions
      REGEX "^[ \t]*#[ \t]*(define|undef)[ \t]+LIBAI_API_VERSION_${part}([ \t(]|$)")
    list(LENGTH definitions count)
    if(NOT count EQUAL 1 OR NOT definitions MATCHES
        "^[ \t]*#[ \t]*define[ \t]+LIBAI_API_VERSION_${part}[ \t]+(0|[1-9][0-9]*)[ \t]*$")
      message(FATAL_ERROR "Invalid libai API version definition: ${part}")
    endif()
    set(version_${part} "${CMAKE_MATCH_1}")
  endforeach()
  set("${output}" "${version_MAJOR}.${version_MINOR}.${version_PATCH}" PARENT_SCOPE)
endfunction()
