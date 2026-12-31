"""Read-only preflight for a developer-authorized, locally prepared port tree.

Does not generate, copy, compile or publish game-derived files. A pass means
only that the known prerequisites exist; it does not establish a full link,
authorization, correct versions, or runtime behavior.
"""
import argparse
import json
from pathlib import Path
import sys
import tomllib

def inspect(root):
    app = root / "app"
    manifest = app / "renut_manifest.toml"
    required = [
        "app/CMakeLists.txt", "app/renut_manifest.toml",
        "app/generated/rexglue.cmake", "app/generated/sources.cmake",
        "app/cmake/fifa16_switch_modules.cmake",
        "app/cmake/fifa16_localize.cmake",
        "sdk/src/kernel/xam/xam_net.cpp",
        "sdk/include/rex/system/xmemory.h",
    ]
    outputs = []
    if manifest.is_file():
        try:
            data = tomllib.loads(manifest.read_text(encoding="utf-8-sig"))
            configs = [i for mod in data.get("modules", []) for i in mod.get("includes", [])]
            for config in configs:
                path = (app / config).resolve()
                if not path.is_relative_to(app.resolve()):
                    raise ValueError("module config outside app")
                required.append(str(path.relative_to(root.resolve())))
                if path.is_file():
                    cfg = tomllib.loads(path.read_text(encoding="utf-8-sig"))
                    dest = (app / cfg["out_directory_path"]).resolve()
                    if not dest.is_relative_to(app.resolve()):
                        raise ValueError("module output outside app")
                    outputs.append(dest)
            main_output = (app / data["entrypoint"]["out_directory_path"]).resolve()
            if not main_output.is_relative_to(app.resolve()):
                raise ValueError("entrypoint output outside app")
            outputs.append(main_output)
        except (ValueError, KeyError, OSError, TypeError) as e:
            return {"status": "blocked", "manifest_error": str(e)}
    missing = [p for p in required if not (root / p).is_file()]
    # Require the exact four generated directories of the inspected port.
    expected = {"generated", "generated_cards", "generated_powdll", "generated_footballcompeng"}
    output_names = {p.name for p in outputs}
    absent_outputs = sorted(expected - output_names)
    missing_sources = [
        str(p.relative_to(root.resolve())) for p in outputs
        if not p.is_dir() or not any(x.is_file() for x in p.rglob("*.cpp"))
    ]
    return {"status": "blocked" if missing or absent_outputs or missing_sources else "presence_check_passed",
            "missing_files": missing, "missing_manifest_outputs": absent_outputs,
            "missing_generated_cpp": missing_sources,
            "note": "Presence check only; full link and runtime test remain mandatory."}

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("port_root", type=Path)
    result = inspect(parser.parse_args().port_root.resolve())
    print(json.dumps(result, indent=2))
    sys.exit(0 if result["status"] == "presence_check_passed" else 2)
