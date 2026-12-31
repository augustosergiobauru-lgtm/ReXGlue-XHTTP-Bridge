"""Read-only XEX2 base/delta pairing check, following public ReXGlue metadata.

Does not decrypt, extract, apply a patch, reconstruct code, or verify entitlement.
Outputs only comparison results; no signature bytes or image data are exported.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path


def parse_header(data):
    if len(data) < 24 or data[:4] != b"XEX2":
        raise ValueError("not an XEX2 header")
    flags, end, _, security, count = struct.unpack_from(">5I", data, 4)
    if not 24 + count * 8 <= end <= len(data):
        raise ValueError("invalid XEX2 header bounds")
    entries = dict(struct.unpack_from(">2I", data, 24 + i * 8) for i in range(count))
    if len(entries) != count:
        raise ValueError("duplicate optional header")
    return flags, end, security, entries


def check(base, patch):
    bf, be, bs, bh = parse_header(base)
    pf, pe, _, ph = parse_header(patch)
    if bf & 0x70 or not pf & 0x70:
        raise ValueError("expected base and patch flags")
    off = ph.get(0x000005FF)
    if off is None or not 24 <= off <= pe - 0x4C:
        raise ValueError("missing or invalid delta descriptor")
    size, target, source = struct.unpack_from(">3I", patch, off)
    if size < 0x4C or off + size > pe or not 24 <= bs <= be - 0x108:
        raise ValueError("invalid descriptor or base security bounds")
    # Same source-signature comparison used by public XexModule::ApplyPatch,
    # pinned sdk/src/system/xex_module.cpp lines 295–305. No cryptographic
    # verification of the signature itself or license claim is performed.
    match = hashlib.sha1(base[bs + 8:bs + 0x108]).digest() == patch[off + 12:off + 32]
    execution_ids_match = None
    if 0x00040006 in bh and 0x00040006 in ph:
        x, y = bh[0x00040006], ph[0x00040006]
        if not 24 <= x <= be - 24 or not 24 <= y <= pe - 24:
            raise ValueError("invalid optional execution metadata")
        execution_ids_match = base[x+12:x+16] == patch[y+12:y+16]
    return {"signature_fingerprint_matches": match,
            "source_version_raw": f"0x{source:08x}",
            "target_version_raw": f"0x{target:08x}",
            "execution_ids_match_when_present": execution_ids_match,
            "pair_matches": match and execution_ids_match is not False}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", type=Path)
    parser.add_argument("patch", type=Path)
    args = parser.parse_args()
    result = check(args.base.read_bytes(), args.patch.read_bytes())
    print(json.dumps(result, indent=2))
    raise SystemExit(0 if result["pair_matches"] else 2)
