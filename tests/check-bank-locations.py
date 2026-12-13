"""Exercise a missing bank, VST3 resource lookup, and invalid local banks."""

import io
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import wave
from zipfile import ZIP_DEFLATED, ZipFile


def wav(pcm, channels=1, rate=8000):
    out = io.BytesIO()
    with wave.open(out, "wb") as file:
        file.setparams((channels, 2, rate, 0, "NONE", "not compressed"))
        file.writeframes(struct.pack(f"<{len(pcm)}h", *pcm))
    return out.getvalue()


def bank(output, catalog=None, entries=()):
    with ZipFile(output, "w", ZIP_DEFLATED) as archive:
        if catalog is not None:
            archive.writestr("catalog.json", json.dumps(catalog))
        for filename, data in entries:
            archive.writestr(filename, data)
    return output


def main(host):
    with TemporaryDirectory() as directory:
        root = Path(directory)
        executable = root / "Binary" / host.name
        executable.parent.mkdir()
        shutil.copy2(host, executable)
        resources = root / "Resources"
        resources.mkdir()
        subprocess.run([executable, "bank-absent"], check=True)
        rows = [
            {"id": "tail", "name": "Last", "scientific": "First fixture", "filename": "tail.wav"},
            {"id": "head", "name": "First", "scientific": "Second fixture", "filename": "head.wav"},
        ]
        last = ("tail.wav", wav((0, 26000)))
        first = ("head.wav", wav((26000, 0)))
        bank(resources / "Dengue Birds.bank", rows, [last, first])
        subprocess.run([executable, "bank-short"], check=True)
        too_long = bytearray(wav((1000, 2000)))
        limit = 2 * 11_520_001
        struct.pack_into("<I", too_long, 4, 36 + limit)
        struct.pack_into("<I", too_long, 40, limit)
        invalid = [
            bank(root / "no-catalog.bank"), bank(root / "not-an-array.bank", {}),
            bank(root / "empty.bank", []), bank(root / "missing-recording.bank", rows, [last]),
        ]
        for name, data in {
            "not-wav": b"Unknown container",
            "stereo": wav((10000, -10000) * 4, channels=2),
            "low-rate": wav((10000, -10000), rate=7999),
            "short": wav((10000,)),
            "truncated": too_long,
            "long": too_long + bytes(limit - 4),
        }.items():
            invalid.append(bank(root / f"{name}.bank", rows, [last, ("head.wav", data)]))
        subprocess.run([executable, "bank-invalid", *invalid], check=True)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
