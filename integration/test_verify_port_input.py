"""Regression tests for the read-only public build-input gate.

All files are synthetic metadata or empty C++ fixtures; no title material.
"""
import importlib.util
from pathlib import Path
import tempfile
import unittest

SCRIPT = Path(__file__).with_name("verify-port-input.py")
SPEC = importlib.util.spec_from_file_location("verify_port_input", SCRIPT)
GATE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GATE)

MODULES = ("cards", "powdll", "footballcompeng")

class BuildInputGate(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        for name in (
            "app/CMakeLists.txt",
            "app/cmake/fifa16_switch_modules.cmake",
            "app/cmake/fifa16_localize.cmake",
            "sdk/src/kernel/xam/xam_net.cpp",
            "sdk/include/rex/system/xmemory.h",
        ):
            self.write(name, "# synthetic fixture\n")
        manifest = '[entrypoint]\nout_directory_path = "generated"\n'
        for key in MODULES:
            manifest += f'\n[[modules]]\nincludes = ["config/dll_{key}.toml"]\n'
            self.write(f"app/config/dll_{key}.toml",
                       f'out_directory_path = "generated_{key}"\n')
        self.write("app/renut_manifest.toml", manifest)

    def write(self, name, value):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(value, encoding="utf-8")

    def populate(self):
        for name in ("generated", *(f"generated_{key}" for key in MODULES)):
            self.write(f"app/{name}/fixture.cpp", "// synthetic empty fixture\n")
        for name in ("rexglue.cmake", "sources.cmake"):
            self.write(f"app/generated/{name}", "# synthetic empty fixture\n")

    def test_public_metadata_only_is_blocked(self):
        result = GATE.inspect(self.root)
        self.assertEqual(result["status"], "blocked")
        self.assertEqual(len(result["missing_generated_cpp"]), 4)
        self.assertEqual(len(result["missing_files"]), 2)

    def test_complete_synthetic_presence_is_not_runtime_validation(self):
        self.populate()
        result = GATE.inspect(self.root)
        self.assertEqual(result["status"], "presence_check_passed")
        self.assertIn("runtime test remain mandatory", result["note"])

    def test_no_cpp_in_one_module_blocks(self):
        self.populate()
        (self.root / "app/generated_cards/fixture.cpp").unlink()
        result = GATE.inspect(self.root)
        self.assertEqual(result["status"], "blocked")
        self.assertIn("app/generated_cards", result["missing_generated_cpp"])

    def test_config_outside_app_is_rejected(self):
        self.write("app/renut_manifest.toml",
                   '[entrypoint]\nout_directory_path = "generated"\n'
                   '[[modules]]\nincludes = ["../outside.toml"]\n')
        result = GATE.inspect(self.root)
        self.assertEqual(result["status"], "blocked")
        self.assertEqual(result["manifest_error"], "module config outside app")

    def test_generated_output_outside_app_is_rejected(self):
        self.write("app/config/dll_cards.toml",
                   'out_directory_path = "../outside"\n')
        result = GATE.inspect(self.root)
        self.assertEqual(result["status"], "blocked")
        self.assertEqual(result["manifest_error"], "module output outside app")

if __name__ == "__main__":
    unittest.main()
