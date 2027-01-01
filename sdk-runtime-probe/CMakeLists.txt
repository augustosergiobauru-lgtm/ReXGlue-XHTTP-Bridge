cmake_minimum_required(VERSION 3.25)
project(ReXGluePhysicalRuntimeProbe LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_subdirectory(../integration/runtime-target-check runtime-gate EXCLUDE_FROM_ALL)
add_executable(rex_runtime_probe main.cpp)
target_include_directories(rex_runtime_probe PRIVATE ../include ../integration)
target_include_directories(rex_runtime_probe SYSTEM BEFORE PRIVATE "${PUBLIC_SDK_ROOT}/switch_compat")
target_link_libraries(rex_runtime_probe PRIVATE rexruntime rexglue_switch_startup rex::nvk nx)
# Match the SDK's own Switch target link policy: the real guest memory
# exception handler, static registrations and cvars require whole archive.
target_link_options(rex_runtime_probe PRIVATE "LINKER:--whole-archive,$<TARGET_FILE:rexruntime>,--no-whole-archive")
set_property(TARGET rex_runtime_probe APPEND PROPERTY LINK_DEPENDS "$<TARGET_FILE:rexruntime>")
target_compile_definitions(rex_runtime_probe PRIVATE REXGLUE_BUILD_CONFIG="$<CONFIG>")
foreach(wrapper __wrap_wcsftime __wrap___ssvfiscanf_r __wrap__svfiprintf_r)
  target_link_options(rex_runtime_probe PRIVATE "LINKER:-u,${wrapper}")
endforeach()
# Preserve the public export roots even with SDK section garbage collection.
foreach(name Startup Shutdown Open CloseHandle Connect SetStatusCallback
    OpenRequest OpenRequestUsingMemory SendRequest ReceiveResponse QueryHeaders
    ReadData WriteData QueryOption SetOption DoWork SetCredentials QueryAuthSchemes
    CrackUrlW CrackUrl CreateUrl CreateUrlW ResetPerfCounters GetPerfCounters)
  target_link_options(rex_runtime_probe PRIVATE "LINKER:-u,__imp__NetDll_XHttp${name}")
endforeach()
target_link_options(rex_runtime_probe PRIVATE "LINKER:--no-undefined")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/runtime-probe-elf.txt" CONTENT "$<TARGET_FILE:rex_runtime_probe>\n")
