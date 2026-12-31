"""Restore public FFmpeg build headers in a disposable pinned SDK checkout.

Only the exact public platform config and the fork's public WMV3 overlay are
included; the AV_HAVE_ flags follow the vendored configure rule. No title
inputs, binary recompilation, network or credential changes.
"""
from pathlib import Path
import argparse
import re
import subprocess

PIN = "8695245484c6520319bf0694491c223954b60bee"
PREFIX = "sdk/thirdparty/FFmpeg/"
BLOBS = {
    "configure": "066c6207862f8a7d37998c065da7ef1ac1b98722",
    "config_windows_x86_64.h": "bdd54a2aedccb7a36de8271831e79e78b1f1a758",
    "config_linux_x86_64.h": "d251076f36d0393d322c4fdc43ef09da450de5b1",
    "config_linux_aarch64.h": "a1d2bd521f5dd8701223b03c0675a7a99df62759",
    "config_switch_aarch64.h": "00435959097bbc3e8ad37af869e3eea9dda01cc1",
    "config_masseffect_wmv3.h": "bdd92079e4a01ba3cdf657e69ed6173476f08c2e",
    "RELEASE": "f21705d0f255c737e080d73e22ad53fff87c571e",
    "ffbuild/version.sh": "9d1e69a121983411dae7d0e07354a0119028cd22",
}

def render_version(release, generator):
    # Mirror the vendored version.sh header format, with explicitly labelled
    # vendored revision instead of accidentally describing the parent git repo.
    if release.strip() != "4.4" or 'NEW_REVISION="#define FFMPEG_VERSION' not in generator:
        raise ValueError("unexpected vendored FFmpeg version source")
    version = f"{release.strip()}-vendored-{PIN[:12]}"
    return ("/* Generated from the pinned FFmpeg RELEASE and vendor revision. */\n"
            "#ifndef AVUTIL_FFVERSION_H\n#define AVUTIL_FFVERSION_H\n"
            f'#define FFMPEG_VERSION "{version}"\n'
            "#endif /* AVUTIL_FFVERSION_H */\n")

def render(platform, config, configure):
    if platform not in ("windows", "linux", "switch"):
        raise ValueError("unsupported public SDK platform")
    public_list = re.findall(r'^HAVE_LIST_PUB="\s*(.*?)"', configure, re.M | re.S)
    if len(public_list) != 1 or public_list[0].split() != ["bigendian", "fast_unaligned"]:
        raise ValueError("unexpected vendored FFmpeg public feature list")
    if "print_config AV_HAVE_ $TMPH $HAVE_LIST_PUB" not in configure:
        raise ValueError("unexpected vendored FFmpeg public feature generator")
    features = {}
    for name in ("BIGENDIAN", "FAST_UNALIGNED"):
        vals = re.findall(r"^#define HAVE_" + name + r" ([01])\s*$", config, re.M)
        if len(vals) != 1:
            raise ValueError("ambiguous feature macro " + name)
        features[name] = vals[0]
    if features != {"BIGENDIAN": "0", "FAST_UNALIGNED": "1"}:
        raise ValueError("unexpected platform configuration")
    header = "config_switch_aarch64.h" if platform == "switch" else f"config_{platform}_x86_64.h"
    private = ("/* Wrapper around the pinned public platform config and fork overlay. */\n"
               "#ifndef REX_PUBLIC_FFMPEG_CONFIG_H\n#define REX_PUBLIC_FFMPEG_CONFIG_H\n"
               f'#include "{header}"\n'
               '#include "config_masseffect_wmv3.h"\n'
               "#endif\n")
    public = ("/* Generated from the public vendored configure feature list. */\n"
              "#ifndef AVUTIL_AVCONFIG_H\n#define AVUTIL_AVCONFIG_H\n" +
              "".join(f"#define AV_HAVE_{name} {value}\n" for name,value in features.items()) +
              "#endif /* AVUTIL_AVCONFIG_H */\n")
    return private, public

def prepare(root, platform):
    def git(*args):
        return subprocess.check_output(["git", "-C", str(root), *args])
    if git("rev-parse", "HEAD").decode().strip() != PIN:
        raise ValueError("unexpected public SDK checkout revision")
    ffmpeg = root / PREFIX
    def verified(name):
        if git("rev-parse", f"HEAD:{PREFIX}{name}").decode().strip() != BLOBS[name]:
            raise ValueError("unexpected tracked configuration: " + name)
        tracked = git("show", f"HEAD:{PREFIX}{name}").decode().replace("\r\n", "\n")
        if (ffmpeg / name).read_text(encoding="utf-8") != tracked:
            raise ValueError("locally modified configuration: " + name)
        return tracked
    name = "config_linux_aarch64.h" if platform == "switch" else f"config_{platform}_x86_64.h"
    config, configure = verified(name), verified("configure")
    if platform == "switch":
        switch_config = verified("config_switch_aarch64.h")
        if '#include "config_linux_aarch64.h"' not in switch_config:
            raise ValueError("unexpected Switch config base")
        if re.search(r"^\s*#\s*(?:undef|define)\s+HAVE_(BIGENDIAN|FAST_UNALIGNED)\b", switch_config, re.M):
            raise ValueError("Switch configuration overrides public features")
    verified("config_masseffect_wmv3.h")
    private, public = render(platform, config, configure)
    if (ffmpeg / "VERSION").exists():
        raise ValueError("unexpected FFmpeg VERSION override")
    version = render_version(verified("RELEASE"), verified("ffbuild/version.sh"))
    targets = {ffmpeg/"config.h": private, ffmpeg/"libavutil/avconfig.h": public,
               ffmpeg/"libavutil/ffversion.h": version}
    for path, content in targets.items():
        if path.exists() and path.read_text(encoding="utf-8") != content:
            raise ValueError("refusing to replace existing configuration: " + path.name)
    for path, content in targets.items():
        if not path.exists():
            path.write_text(content, encoding="utf-8", newline="\n")
    print("Restored three public FFmpeg headers from pinned configuration: " + platform)
    print("AV_HAVE_BIGENDIAN=0; AV_HAVE_FAST_UNALIGNED=1. Fork codec overlay preserved.")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("disposable_port_root", type=Path)
    parser.add_argument("platform", choices=("windows","linux","switch"))
    args = parser.parse_args()
    prepare(args.disposable_port_root.resolve(), args.platform)
