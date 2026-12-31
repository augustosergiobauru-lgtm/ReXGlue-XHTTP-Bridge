# Public SDK host build feasibility (2026-12-31)

Scope: validate compilation of the existing public ReXGlue tooling, without
game binaries, keys, generated title sources, assets, or any title rebuild.

Pinned public source: Spawnn-7/FIFA-16-nx
8695245484c6520319bf0694491c223954b60bee.

- sdk/README.md documents host generator builds; sdk/CMakeLists.txt supports
  Clang 18+ on host, with Linux and Windows presets. Public sources for
  the generator and SDL3, glslang, fmt and FFmpeg headers were confirmed.
- tools/pc_env.bat identifies the author's Windows Clang/MSVC ABI setup.
  Dedicated Linux and Windows workflows build the public SDK target only.
- app/renut_manifest.toml lists main executable and three named DLLs.
  The public project_recompiler.cpp, lines 279–285, returns an IO error
  when any configured DLL path is absent. The existing official complete
  manifest therefore does not accept missing base modules.
- app/src/fifa16_static_modules.cpp also registers three static DLL
  modules when the module link is enabled. Removing manifest entries
  is not established as a safe/supported build configuration.
- Read-only checks confirmed the four base modules and four patch files
  are available privately; both newly received base modules have valid XEX2
  headers and readable import tables. Patch pairing and runtime ABI are
  not established by presence checks. Keep licensed title files local.
- Windows SDK host generator build and startup passed in workflow
  https://github.com/augustosergiobauru-lgtm/ReXGlue-XHTTP-Bridge/actions/runs/53016139233.
  Linux host build still has a C++23 std::expected compatibility error.
- The new runtime-target workflow uses the actual public SDK CMake target
  `rexruntime`, the pinned Switch toolchain and the shared integration
  function, without constructing any application executable. It checks
  the archive for exactly 24 unique XHTTP definitions, of which 16 belong
  to the bridge and eight to the original SDK. A successful archive build
  still would not establish a final executable link or runtime behavior.
- Public SDK tool startup is only a tooling feasibility result. It is
  not proof of a completed title build, an integrated NRO, callback
  compatibility, online authentication or physical Switch validation.

Evidence links:
- https://github.com/Spawnn-7/FIFA-16-nx/blob/8695245484c6520319bf0694491c223954b60bee/sdk/src/codegen/project_recompiler.cpp#L278-L285
- https://github.com/Spawnn-7/FIFA-16-nx/blob/8695245484c6520319bf0694491c223954b60bee/app/renut_manifest.toml
- https://github.com/Spawnn-7/FIFA-16-nx/blob/8695245484c6520319bf0694491c223954b60bee/tools/pc_env.bat
