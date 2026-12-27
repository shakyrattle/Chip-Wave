#!/usr/bin/env python3
"""Gathers the files of a GitHub release in release/. Run by `make release`, after both builds.

update.txt    what the app reads to learn about the release (source/core/update.h)
notes.md      the text for the release's page: that version's part of CHANGELOG.md, and how to install it
LICENSES.txt  the licenses of the parts made by others
"""
import os
import re
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "release"
LICENSES = Path(os.environ.get("DEVKITPRO", "/opt/devkitpro")) / "portlibs" / "3ds" / "licenses"
NOTES, NOTE_LEN = 4, 44  # as in source/core/update.h

INSTALL = """## Install

**Already have version 0.10 or newer?** Open Chip Wave: Blip tells you about the update, or tap SETTINGS, then UPDATE.

**From the 3DS:** scan this with [3dsDL](https://github.com/ankushKun/3dsDL): **Scan QR Code**, **Download**, then install it. Or with FBI: **Remote Install**, then **Scan QR Code**. It always installs the latest version, on the HOME Menu.

<img src="https://raw.githubusercontent.com/shakyrattle/Chip-Wave/main/docs/install-qr.png" alt="QR code that installs the latest version of Chip Wave" width="235">

**From a computer:** install `chipwave.cia` with FBI, or copy `chipwave.3dsx` into the `3ds` folder of the SD card for the Homebrew Launcher.

**No sound?** The console's DSP firmware has to be dumped once. The [README](https://github.com/shakyrattle/Chip-Wave#install) explains how, and has the controls.

`update.txt` is for the app itself, and `LICENSES.txt` has the licenses of the parts made by others.
"""


def main():
    version = re.search(r'CHIPWAVE_VERSION "([^"]+)"', (ROOT / "source/ui/version.h").read_text()).group(1)
    if not re.fullmatch(r"\d{1,3}\.\d{1,3}(\.\d{1,3})?", version):
        sys.exit("The version must be two or three numbers, such as 0.10 or 0.10.1.")
    part = re.search(r"^## %s\n(.*?)(?=^## |\Z)" % re.escape(version), (ROOT / "CHANGELOG.md").read_text(), re.S | re.M)
    if not part:
        sys.exit("CHANGELOG.md says nothing about %s yet." % version)
    headlines = re.findall(r"^- \*\*(.+?):?\*\*", part.group(1), re.M)[:NOTES]
    if not headlines:
        sys.exit("Start the changes with a short headline: - **Like this:** then the rest.")
    for h in headlines:
        if len(h) > NOTE_LEN or not h.isascii():
            sys.exit("This headline doesn't fit in the app (%d plain letters at most): %s" % (NOTE_LEN, h))

    lines = ["CHIP WAVE UPDATE 1", "version = " + version] + ["note = " + h for h in headlines]
    OUT.mkdir(exist_ok=True)
    for kind in ("3dsx", "cia"):
        data = (ROOT / ("chipwave." + kind)).read_bytes()
        if kind == "3dsx" and b"ChipWave/" + version.encode() + b"\0" not in data:
            sys.exit("chipwave.3dsx isn't version %s: build it again." % version)
        (OUT / ("chipwave." + kind)).write_bytes(data)
        lines.append("%s = %d %08x" % (kind, len(data), zlib.crc32(data)))
    text = "\n".join(lines) + "\n"
    if len(text) >= 1024:
        sys.exit("update.txt is too long for the app.")
    (OUT / "update.txt").write_text(text)
    (OUT / "notes.md").write_text(part.group(1).strip() + "\n\n" + INSTALL)
    parts = [("The parts of Chip Wave made by others", ROOT / "THIRD-PARTY.md"), ("curl", LICENSES / "3ds-curl" / "COPYING"),
             ("Mbed TLS", LICENSES / "3ds-mbedtls" / "LICENSE"), ("zlib", LICENSES / "3ds-zlib" / "LICENSE")]
    (OUT / "LICENSES.txt").write_text("\n\n".join("%s\n%s\n\n%s\n" % (t, "=" * len(t), p.read_text(errors="replace").strip()) for t, p in parts))
    print(text)
    print("In release/: make a release with the tag v%s, notes.md as its text and the four other files attached." % version)


main()
