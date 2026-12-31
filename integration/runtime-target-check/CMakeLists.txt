cmake_minimum_required(VERSION 3.25)
project(ReXGlueRuntimeIntegrationCheck LANGUAGES C CXX)

# Build the actual public SDK library, not a mock or a new launcher.
if(NOT REXGLUE_PLATFORM_SWITCH OR NOT DEFINED PUBLIC_SDK_ROOT)
  message(FATAL_ERROR "Use the pinned Switch SDK and its toolchain")
endif()
if(NOT REX_XHTTP_PORT_LINK)
  message(FATAL_ERROR "This check requires explicit, build-only XHTTP integration")
endif()
get_filename_component(PUBLIC_SDK_ROOT "${PUBLIC_SDK_ROOT}" REALPATH)
add_subdirectory("${PUBLIC_SDK_ROOT}" public-sdk EXCLUDE_FROM_ALL)
include("${CMAKE_CURRENT_LIST_DIR}/../switch-curl.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../port-link.cmake")
rex_xhttp_switch_curl()
rex_xhttp_link_runtime(rex_xhttp_switch_curl)

# The real static runtime must contain the three bridge translation units and
# retain its own XAM networking implementation. No generated guest sources.
get_target_property(runtime_src rexruntime SOURCES)
get_target_property(runtime_defs rexruntime COMPILE_DEFINITIONS)
foreach(unit rex_sdk_binding runtime_http xhttp_bridge xam_net)
  if(NOT "${runtime_src}" MATCHES "${unit}\\.cpp")
    message(FATAL_ERROR "Missing runtime compilation unit: ${unit}")
  endif()
endforeach()
if(NOT "${runtime_defs}" MATCHES "REX_XHTTP_EXPERIMENTAL_BINDING=1")
  message(FATAL_ERROR "Missing runtime export guard")
endif()

# Save the exact archive location for CI without relying on SDK output layout.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/runtime-archive.txt" CONTENT "$<TARGET_FILE:rexruntime>\n")
