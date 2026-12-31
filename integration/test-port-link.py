"""Configure-only target graph checks; no game build, no execution."""
import pathlib, subprocess, sys, tempfile

sdk = pathlib.Path(sys.argv[1]).resolve()
module = pathlib.Path(__file__).with_name("port-link.cmake").resolve()
net = sdk / "src/kernel/xam/xam_net.cpp"
with tempfile.TemporaryDirectory() as td:
    root = pathlib.Path(td)
    system = sdk / "src/system"
    system.mkdir(parents=True, exist_ok=True)
    cm = system / "CMakeLists.txt"
    if cm.exists():
        raise SystemExit("Use sparse test SDK copy without system/CMakeLists.txt")
    cm.write_text(f'add_library(rexruntime STATIC "{net.as_posix()}")\n')
    (root / "main.cpp").write_text("int main(){return 0;}\n")
    (root / "CMakeLists.txt").write_text(f'''
cmake_minimum_required(VERSION 3.25)
project(PortLinkGraph LANGUAGES CXX)
set(REXGLUE_PLATFORM_SWITCH TRUE)
add_subdirectory("{system.as_posix()}" sdk-runtime)
add_library(test_curl INTERFACE)
include("{module.as_posix()}")
if(TEST_RUNTIME_ONLY)
  rex_xhttp_link_runtime(test_curl)
else()
  add_executable(renut main.cpp)
  rex_xhttp_link_port(renut test_curl)
endif()
get_target_property(src rexruntime SOURCES)
get_target_property(def rexruntime COMPILE_DEFINITIONS)
if(NOT TEST_RUNTIME_ONLY)
  get_target_property(link renut LINK_LIBRARIES)
endif()
get_target_property(runtime_link rexruntime LINK_LIBRARIES)
if(REX_XHTTP_PORT_LINK)
  foreach(unit rex_sdk_binding runtime_http xhttp_bridge)
    if(NOT "${{src}}" MATCHES "${{unit}}.cpp")
      message(FATAL_ERROR "Missing integration source: ${{unit}}")
    endif()
  endforeach()
  if(NOT "${{def}}" MATCHES "REX_XHTTP_EXPERIMENTAL_BINDING=1" OR
     NOT "${{runtime_link}}" MATCHES "test_curl")
    message(FATAL_ERROR "Incorrect target wiring")
  endif()
  if(NOT TEST_RUNTIME_ONLY AND NOT "${{link}}" MATCHES "rexruntime")
    message(FATAL_ERROR "Incorrect app target wiring")
  endif()
  if(TEST_DUPLICATE)
    rex_xhttp_link_port(renut test_curl)
  endif()
else()
  if("${{src}}" MATCHES "rex_sdk_binding" OR "${{def}}" MATCHES "REX_XHTTP_EXPERIMENTAL_BINDING")
    message(FATAL_ERROR "Disabled module changed the SDK target")
  endif()
endif()
''')
    try:
        for name, enabled, duplicate, runtime_only, ok in [
            ("off", "OFF", "OFF", "OFF", True), ("on", "ON", "OFF", "OFF", True),
            ("duplicate", "ON", "ON", "OFF", False),
            ("runtime-only", "ON", "OFF", "ON", True),
        ]:
            result = subprocess.run(
                ["cmake", "-S", str(root), "-B", str(root / name),
                 "-DREX_XHTTP_PORT_LINK=" + enabled, "-DTEST_DUPLICATE=" + duplicate,
                 "-DTEST_RUNTIME_ONLY=" + runtime_only],
                text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT
            )
            if (result.returncode == 0) != ok or (not ok and "only be linked once" not in result.stdout):
                raise SystemExit(result.stdout)
            print(f"{name}: expected CMake outcome verified")
    finally:
        cm.unlink()
