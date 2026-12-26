#!/usr/bin/env python3
"""Turn the release binaries into ReaClaw.ReaperPkg and a ReaPack index.xml.

usage: package.py --bin-dir DIR --out DIR [--previous-index FILE]

DIR holds the binaries under their release-asset names (see TARGETS). The
version and changelog come from CMakeLists.txt and CHANGELOG.md.

Formats: https://www.reaper.fm/sdk/reaper-package-info.txt
         https://github.com/cfillion/reapack/wiki/Index-Format
"""

import argparse
import datetime
import hashlib
import pathlib
import re
import sys
import xml.etree.ElementTree as ET
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
REPO_URL = "https://github.com/braveness23/reaclaw"
AUTHOR = "braveness23"

# asset name, ReaperPkg folder, ReaPack platforms, file magic, required
#
# Every target installs as reaper_reaclaw.<ext>: a second name in UserPlugins
# would make REAPER load two copies. os_win_64 and win64 also cover arm64ec
# REAPER, which runs x64 extensions.
TARGETS = [
    ("reaper_reaclaw-linux-x86_64.so", "os_linux_x86_64", ("linux64",), b"\x7fELF", True),
    ("reaper_reaclaw-linux-aarch64.so", "os_linux_aarch64", ("linux-aarch64",), b"\x7fELF", True),
    ("reaper_reaclaw-windows-x86_64.dll", "os_win_64", ("win64",), b"MZ", True),
    # STUB: nothing builds this yet. Once a CI job uploads a universal .dylib
    # under this name it is packaged with no other change; then make it required.
    ("reaper_reaclaw-macos-universal.dylib", "os_mac_64",
     ("darwin64", "darwin-arm64"), b"\xca\xfe\xba\xbe", False),
]


def project_version():
    text = (ROOT / "CMakeLists.txt").read_text()
    return re.search(r"project\(reaper_reaclaw VERSION (\d+\.\d+\.\d+)", text).group(1)


def changelog(version):
    text = (ROOT / "CHANGELOG.md").read_text()
    m = re.search(rf"^## \[{re.escape(version)}\][^\n]*\n(.*?)(?=^## \[|\Z)", text, re.M | re.S)
    return m.group(1).strip() if m else ""


def collect(bin_dir):
    found = []
    for asset, folder, platforms, magic, required in TARGETS:
        path = bin_dir / asset
        if not path.is_file():
            if required:
                sys.exit(f"error: missing required binary {path}")
            print(f"note: {asset} not built, leaving it out")
            continue
        data = path.read_bytes()
        if not data.startswith(magic):
            sys.exit(f"error: {path} is not the expected file type")
        found.append((asset, folder, platforms, "reaper_reaclaw" + path.suffix, data))
    return found


def write_reaperpkg(out, version, binaries):
    info = f'NAME "ReaClaw"\nAUTHOR "{AUTHOR}"\nVERSION "{version}"\nURL "{REPO_URL}"\n'
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("reaper-package-info.txt", info)
        for _, folder, _, name, data in binaries:
            z.writestr(f"{folder}/UserPlugins/{name}", data)


def write_index(out, version, binaries, previous):
    index = ET.Element("index", version="1", name="ReaClaw")
    category = ET.SubElement(index, "category", name="Extensions")
    package = ET.SubElement(
        category,
        "reapack",
        name="reaclaw.ext",
        type="extension",
        desc="ReaClaw: REST API for driving REAPER from AI agents and scripts",
    )
    metadata = ET.SubElement(package, "metadata")
    ET.SubElement(metadata, "link", rel="website").text = REPO_URL

    now = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    release = ET.SubElement(package, "version", name=version, author=AUTHOR, time=now)
    notes = changelog(version)
    if notes:
        ET.SubElement(release, "changelog").text = notes
    for asset, _, platforms, name, data in binaries:
        # Multihash: 0x12 = SHA-256, 0x20 = 32 bytes.
        digest = "1220" + hashlib.sha256(data).hexdigest()
        url = f"{REPO_URL}/releases/download/v{version}/{asset}"
        for platform in platforms:
            source = ET.SubElement(release, "source", platform=platform, file=name, hash=digest)
            source.text = url

    # Keep older versions so people can still pin or downgrade.
    if previous:
        for old in ET.parse(previous).iterfind(".//reapack[@name='reaclaw.ext']/version"):
            if old.get("name") != version:
                package.append(old)

    ET.indent(index)
    ET.ElementTree(index).write(out, encoding="utf-8", xml_declaration=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--bin-dir", type=pathlib.Path, required=True)
    ap.add_argument("--out", type=pathlib.Path, required=True)
    ap.add_argument("--previous-index", type=pathlib.Path)
    args = ap.parse_args()

    version = project_version()
    binaries = collect(args.bin_dir)
    args.out.mkdir(parents=True, exist_ok=True)
    write_reaperpkg(args.out / "ReaClaw.ReaperPkg", version, binaries)
    write_index(args.out / "index.xml", version, binaries, args.previous_index)
    print(f"packaged ReaClaw {version}: {', '.join(b[0] for b in binaries)}")


if __name__ == "__main__":
    main()
