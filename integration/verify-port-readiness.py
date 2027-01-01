#!/usr/bin/env python3
"""Read-only baseline preflight; never opens generated code or game binaries.

Run against an independently authorized local source tree. A successful
report is NOT authorization, a working build, or an activation contract.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path

BASELINE = "8695245484c6520319bf0694491c223954b60bee"
PUBLIC = {
    "app/CMakeLists.txt": "51d2ee4dc0e83d748e16f2d799d5ba20dac5fcd3",
    "app/renut_manifest.toml": "a9725a801814c3fb44ac67d1a9f711425b7836d1",
    "app/renut_config.toml": "ccd22a0d1d9e2dffcae23a248b8406e0da65d9fa",
    "app/cmake/fifa16_switch_modules.cmake": "ba563fdb4380c5720f1fd1b6151b900b69bcd44c",
    "app/cmake/fifa16_localize.cmake": "e0f7a35e5856fea59181ee10da8c08d2087579a1",
    "sdk/src/kernel/xam/xam_net.cpp": "c7a57bfc7234a283b85335013e38356cb1b407e8",
    "sdk/include/rex/system/xmemory.h": "5ab632823cdc2880921b63ff534b93028fd4ae20",
    "sdk/CMakeLists.txt": "c74088c8571b1e5240ec2d9ecf36f0d3732bda61",
    "app/config/dll_cards.toml": "7c5ad79265393e1a492cb6bf9b9e8d210e76c079",
    "app/config/dll_powdll.toml": "e17c8cd2f7554d16562e33ae344458417909fd73",
    "app/config/dll_footballcompeng.toml": "9384f490053901ed93eac1b28199ca0e54d8fda6",
    "sdk/include/rex/hook.h": "1b7f1ae0b11c685e9b7f153eb1195277d7b9b158",
    "sdk/include/rex/ppc/function.h": "ea02ec8368289d99c00eef3f8cc09bd8c6a91e8f",
    "app/config/renut_hooks.toml": "2fff5156c6b8b045e2fc24c35ebddb0d6e3f89f8",
    "tools/post_codegen.py": "2845b245091d1c478e5a0e3034491fef23898172",
    "app/src/renut_app.h": "8978591907b8cd6fb52426bde5ef42ed4e9e7432",
    "app/src/fifa16_static_modules.cpp": "f54366d1e193edc88a70ea624d138e779232bd64",
    "sdk/src/system/xsocket.cpp": "5a2480d925da6fb696855eb3948615dceb331480",
    "sdk/src/kernel/xam/export_table.inc": "709d034fb220289cf82bded92f64a16e70cfb443",
}
GENERATED_DIRS = (
    "app/generated", "app/generated_cards", "app/generated_powdll",
    "app/generated_footballcompeng",
)
GENERATED_BUILD_FILES = (
    "app/generated/rexglue.cmake", "app/generated/sources.cmake",
)


def safe_path(root, relative):
    """Reject every symlink under the designated root, even internal links."""
    p = root
    for part in Path(relative).parts:
        if part in ("", ".", "..") or Path(part).is_absolute():
            raise ValueError("unsafe path")
        p = p / part
        if p.is_symlink():
            raise ValueError("symlink")
    return p


def public_status(root, relative, expected):
    try:
        p = safe_path(root, relative)
        if not p.exists():
            return "missing"
        if not p.is_file():
            return "invalid"
        if p.stat().st_size > 2 * 1024 * 1024:
            return "review_required"
        data = p.read_bytes()
        blob = hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()
        return "match" if blob == expected else "review_required"
    except (OSError, ValueError):
        return "unreadable_or_unsafe"


def generated_meta(root, relative, directory):
    try:
        p = safe_path(root, relative)
        if not p.exists():
            return {"status": "missing"}
        if not directory:
            # Metadata only: do not open generated CMake or source files.
            return {"status": "present" if p.is_file() and p.stat().st_size else "invalid"}
        if not p.is_dir():
            return {"status": "invalid"}
        count = 0
        def raise_walk_error(exc):
            raise exc
        for here, dirs, files in os.walk(p, followlinks=False, onerror=raise_walk_error):
            base = Path(here)
            if any((base / name).is_symlink() for name in dirs + files):
                return {"status": "unreadable_or_unsafe"}
            for name in files:
                q = base / name
                if q.suffix == ".cpp" and q.is_file() and q.stat().st_size:
                    count += 1
        return {"status": "present" if count else "empty", "cpp_count": count}
    except (OSError, ValueError):
        return {"status": "unreadable_or_unsafe"}


def inspect(root, public=PUBLIC):
    root = Path(root).resolve()
    public_results = {p: public_status(root, p, sha) for p, sha in public.items()}
    generated = {p: generated_meta(root, p, True) for p in GENERATED_DIRS}
    generated.update({p: generated_meta(root, p, False) for p in GENERATED_BUILD_FILES})
    ready = (root.is_dir() and all(v == "match" for v in public_results.values())
             and all(v["status"] == "present" for v in generated.values()))
    return {
        "schema": 2,
        "public_baseline": BASELINE,
        "status": "ready_for_authorized_build_review" if ready else "blocked_or_review_required",
        "public_files": public_results,
        "generated_metadata": generated,
        "title_authorization": "not_established_by_this_check",
        "native_callback_contract": "not_verified",
        "bridge_activation": "disabled",
        "note": "Metadata preflight only; no generated source or game binary opened. "
                "A full authorized source build and verified runtime contract are still required.",
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port_root", type=Path)
    result = inspect(parser.parse_args().port_root)
    print(json.dumps(result, indent=2))
    raise SystemExit(0 if result["status"] == "ready_for_authorized_build_review" else 2)

