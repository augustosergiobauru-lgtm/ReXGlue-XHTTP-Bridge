cmake_minimum_required(VERSION 3.25)
project(ReXGlueRuntimeIntegrationCheck LANGUAGES C CXX)

# Build the actual public SDK library, not a mock or a new launcher.
if(NOT REXGLUE_PLATFORM_SWITCH OR NOT DEFINED PUBLIC_SDK_ROOT)
  message(FATAL_ERROR "Use the pinned Switch SDK and its toolchain")
endif()
if(NOT REX_XHTTP_PORT_LINK)
  message(FATAL_ERROR "This check requires explicit, build-only XHTTP integration")
endif()
# The SDK creates its Switch startup target before setting its own language standard.
# Inherit C++23 from the parent so that startup headers compile consistently.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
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

# Build-only ELF link closure, with no title data or guest code. Force the
# public SDK XHTTP symbols into the linker without calling any of them. This
# checks the actual static SDK/transport dependency graph rather than a mock.
# No NRO packaging or executable distribution.
add_executable(sdk_link_only link_only.cpp)
target_link_libraries(sdk_link_only PRIVATE rexruntime rexglue_switch_startup rex::nvk nx)
foreach(name Startup Shutdown Open CloseHandle Connect SetStatusCallback
    OpenRequest OpenRequestUsingMemory SendRequest ReceiveResponse QueryHeaders
    ReadData WriteData QueryOption SetOption DoWork SetCredentials QueryAuthSchemes
    CrackUrlW CrackUrl CreateUrl CreateUrlW ResetPerfCounters GetPerfCounters)
  target_link_options(sdk_link_only PRIVATE "LINKER:-u,__imp__NetDll_XHttp${name}")
endforeach()
# The pinned SDK defines these wrappers in rexcore's library_text_switch.cpp,
# included in rexruntime. libstdc++ and newlib reference them only after the
# runtime archive is searched. Pull the real SDK implementation in explicitly;
# keep the startup --wrap options and strict undefined-symbol checking intact.
foreach(wrapper __wrap_wcsftime __wrap___ssvfiscanf_r __wrap__svfiprintf_r)
  target_link_options(sdk_link_only PRIVATE "LINKER:-u,${wrapper}")
endforeach()
target_link_options(sdk_link_only PRIVATE "LINKER:--no-undefined")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/sdk-link-only.txt" CONTENT "$<TARGET_FILE:sdk_link_only>\n")
