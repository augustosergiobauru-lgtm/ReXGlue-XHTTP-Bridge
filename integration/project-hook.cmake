# Optional project include for an authorized, already buildable Switch port.
# Use CMAKE_PROJECT_<project>_INCLUDE, not a source-file modification.
include_guard(GLOBAL)
if(NOT REX_XHTTP_PORT_LINK)
  return()
endif()
if(NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  message(FATAL_ERROR "XHTTP project hook must belong to the top-level application")
endif()
if(NOT REXGLUE_PLATFORM_SWITCH OR NOT REX_XHTTP_PORT_TARGET)
  message(FATAL_ERROR "Opt-in XHTTP requires a Switch toolchain and explicit REX_XHTTP_PORT_TARGET")
endif()

function(_rex_xhttp_finish_project)
  if(NOT TARGET "${REX_XHTTP_PORT_TARGET}" OR NOT TARGET rexruntime)
    message(FATAL_ERROR "The authorized application and source SDK target must already exist")
  endif()
  include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/switch-curl.cmake")
  include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/port-link.cmake")
  rex_xhttp_switch_curl()
  rex_xhttp_link_port("${REX_XHTTP_PORT_TARGET}" rex_xhttp_switch_curl)
endfunction()

# At project() time there is no application target yet. Defer until all
# original SDK, application and module declarations finish configuring.
cmake_language(DEFER CALL _rex_xhttp_finish_project)
