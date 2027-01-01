import hashlib
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("readiness", Path(__file__).with_name("verify-port-readiness.py"))
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


class ReadinessTests(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory()
        self.root = Path(self.t.name)
        self.public = {"app/CMakeLists.txt": hashlib.sha1(b"blob 7\0fixture").hexdigest()}
        self.put("app/CMakeLists.txt", b"fixture")

    def tearDown(self):
        self.t.cleanup()

    def put(self, p, data=b"fixture"):
        dest = self.root / p
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)

    def populate(self):
        for d in mod.GENERATED_DIRS:
            self.put(d+"/synthetic.cpp")
        for f in mod.GENERATED_BUILD_FILES:
            self.put(f)

    def report(self):
        return mod.inspect(self.root, self.public)

    def test_missing_generated_blocks(self):
        r = self.report()
        self.assertEqual(r["status"], "blocked_or_review_required")
        self.assertTrue(all(x["status"] == "missing" for x in r["generated_metadata"].values()))

    def test_complete_fixture_not_activation(self):
        self.populate()
        r = self.report()
        self.assertEqual(r["status"], "ready_for_authorized_build_review")
        self.assertEqual(r["native_callback_contract"], "not_verified")
        self.assertEqual(r["bridge_activation"], "disabled")

    def test_empty_cpp_blocks(self):
        self.populate()
        self.put(mod.GENERATED_DIRS[0]+"/synthetic.cpp", b"")
        self.assertEqual(self.report()["status"], "blocked_or_review_required")

    def test_modified_public_file_blocks(self):
        self.populate()
        self.put("app/CMakeLists.txt", b"changed")
        self.assertEqual(self.report()["public_files"]["app/CMakeLists.txt"], "review_required")
        self.assertEqual(self.report()["status"], "blocked_or_review_required")

    def test_symlink_blocks(self):
        self.populate()
        p = self.root / mod.GENERATED_DIRS[0] / "escape.cpp"
        p.symlink_to(self.root / "app/CMakeLists.txt")
        self.assertEqual(self.report()["generated_metadata"][mod.GENERATED_DIRS[0]]["status"], "unreadable_or_unsafe")

    def test_public_symlink_blocks(self):
        p = self.root / "app/CMakeLists.txt"
        p.unlink()
        p.symlink_to(self.root / "missing")
        self.assertEqual(self.report()["public_files"]["app/CMakeLists.txt"], "unreadable_or_unsafe")

    def test_generated_content_never_opened(self):
        self.populate()
        original = Path.read_bytes
        def guarded(p):
            if any(d in str(p) for d in mod.GENERATED_DIRS):
                raise AssertionError("generated content was opened")
            return original(p)
        with patch.object(Path, "read_bytes", guarded):
            self.assertEqual(self.report()["status"], "ready_for_authorized_build_review")


if __name__ == "__main__":
    unittest.main()

