"""Check for private paths and metadata in assets that ship with the instrument."""

import argparse
from io import BytesIO
from pathlib import Path, PurePosixPath
import re
import struct
from zipfile import ZipFile

PRIVATE_PATH = re.compile(rb"(?:[A-Z]:[\\/]Users[\\/]|/(?:home|Users)/[^/]+/)", re.I)
PNG_PRIVATE = {b"tEXt", b"zTXt", b"iTXt", b"eXIf", b"tIME"}
WAVE_PUBLIC = {b"fmt ", b"data", b"fact", b"JUNK", b"PAD "}
BINARY_MODULES = {".exe", ".dll", ".so", ".vst3"}
TEXT_TYPES = {".cpp", ".h", ".py", ".ps1", ".md", ".json", ".txt", ".yml", ".cmake"}


def png_chunks(data):
    offset = 8
    while offset + 12 <= len(data):
        size, name = struct.unpack_from(">I4s", data, offset)
        yield name
        offset += size + 12


def wav_chunks(data):
    offset = 12
    while offset + 8 <= len(data):
        name, size = struct.unpack_from("<4sI", data, offset)
        yield name
        offset += 8 + size + size % 2


def checked_bytes(name, data):
    extension = PurePosixPath(name).suffix.lower()
    if extension == ".png" and set(png_chunks(data)) & PNG_PRIVATE:
        raise ValueError(f"{name}: unexpected PNG metadata")
    if extension == ".wav" and set(wav_chunks(data)) - WAVE_PUBLIC:
        raise ValueError(f"{name}: unexpected WAV metadata")
    if extension in TEXT_TYPES | BINARY_MODULES or name.endswith("/Dengue Birds"):
        if PRIVATE_PATH.search(data) or PRIVATE_PATH.search(data.replace(b"\0", b"")):
            raise ValueError(f"{name}: embedded private profile path")


def check(path):
    if path.is_dir():
        for file in sorted(path.rglob("*")):
            if file.is_file() and "__pycache__" not in file.parts:
                check(file)
    elif path.suffix in (".bank", ".zip"):
        with ZipFile(path) as archive:
            inspect_archive(archive)
    else:
        checked_bytes(path.name, path.read_bytes())


def inspect_archive(archive):
    if archive.comment:
        raise ValueError("Unexpected ZIP comment")
    for file in archive.infolist():
        if file.comment or file.filename.startswith("/") or ".." in PurePosixPath(file.filename).parts:
            raise ValueError(f"Unexpected ZIP entry: {file.filename}")
        if file.filename.endswith(".bank"):
            with ZipFile(BytesIO(archive.read(file))) as bank:
                inspect_archive(bank)
        else:
            checked_bytes(file.filename, archive.read(file))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paths", nargs="+", type=Path)
    for candidate in parser.parse_args().paths:
        check(candidate)
