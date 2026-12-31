"""Test project include scheduling and opt-in against an invented CMake graph.

No game executable, assets, original title code or NRO is built or loaded.
The SDK source copy used by the existing guard check is disposable.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

sdk = Path(sys.argv[1]).resolve()
hook = Path(__file__).with_name("project-hook.cmake").resolve()
system = sdk / "src/system"
system.mkdir(parents=True, exist_ok=True)
sdk_cmake = system / "CMakeLists.txt"
if sdk_cmake.exists():
    raise SystemExit("use sparse disposable SDK fixture")
net = sdk / "src/kernel/xam/xam_net.cpp"
with tempfile.TemporaryDirectory() as td:
    root = Path(td)
    sdk_cmake.write_text(f'add_library(rexruntime STATIC "{net.as_posix()}")\n')
    try:
        # Fake library layout, only for configure-time target graph inspection.
        # No target is compiled, and these files are never shipped.
        dkp = root / "devkitpro"
        switch = dkp / "portlibs/switch"
        (switch / "lib/pkgconfig").mkdir(parents=True)
        (switch / "include").mkdir()
        (dkp / "libnx/include").mkdir(parents=True)
        (switch / "lib/libcurl.a").touch()
        (switch / "lib/pkgconfig/libcurl.pc").write_text(
            f"prefix={switch}\nlibdir=${{prefix}}/lib\nName: libcurl\n"
            "Description: configure-only fixture\nVersion: 1\nLibs: -L${libdir} -lcurl\n")
        (root / "main.cpp").write_text("int main() { return 0; }\n")
        (root / "CMakeLists.txt").write_text(f'''cmake_minimum_required(VERSION 3.25)
project(ExamplePort LANGUAGES CXX)
add_subdirectory("{system.as_posix()}" sdk-runtime)
add_executable(example_port main.cpp)
target_link_libraries(example_port PRIVATE rexruntime)
file(GENERATE OUTPUT "${{CMAKE_BINARY_DIR}}/graph.txt" CONTENT
"$<TARGET_PROPERTY:rexruntime,SOURCES>\n$<TARGET_PROPERTY:rexruntime,COMPILE_DEFINITIONS>\n$<TARGET_PROPERTY:example_port,LINK_LIBRARIES>\n$<TARGET_PROPERTY:rexruntime,LINK_LIBRARIES>\n")
''')
        for name, enable, switch_flag, target, expected in [
            ("disabled", "OFF", "ON", "example_port", True),
            ("enabled", "ON", "ON", "example_port", True),
            ("missing-target", "ON", "ON", "not_present", False),
            ("host-rejected", "ON", "OFF", "example_port", False),
        ]:
            build = root / name
            result = subprocess.run(["cmake", "-S", str(root), "-B", str(build),
                f"-DCMAKE_PROJECT_ExamplePort_INCLUDE={hook}", f"-DDEVKITPRO={dkp}",
                f"-DREX_XHTTP_PORT_LINK={enable}", f"-DREXGLUE_PLATFORM_SWITCH={switch_flag}",
                f"-DREX_XHTTP_PORT_TARGET={target}"], text=True, capture_output=True)
            if (result.returncode == 0) != expected:
                raise RuntimeError(result.stdout + result.stderr)
            if expected:
                sources, defs, links, runtime_links = (build / "graph.txt").read_text().splitlines()
                assert links.split(";").count("rexruntime") == 1, links
                if enable == "ON":
                    for unit in ("rex_sdk_binding.cpp", "runtime_http.cpp", "xhttp_bridge.cpp"):
                        assert sources.count(unit) == 1, sources
                    assert "REX_XHTTP_EXPERIMENTAL_BINDING=1" in defs
                    assert "rex_xhttp_switch_curl" in runtime_links
                else:
                    assert "rex_sdk_binding.cpp" not in sources
                    assert "REX_XHTTP_EXPERIMENTAL_BINDING" not in defs
            elif name == "missing-target":
                assert "must already exist" in result.stderr
            else:
                assert "requires a Switch toolchain" in result.stderr
            print(name + ": verified")
    finally:
        sdk_cmake.unlink()
