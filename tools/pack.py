"""Build the local instrument bank from individually documented WAV recordings."""
import argparse
import hashlib
import io
import json
import math
import os
from pathlib import Path
import re
import struct
import tempfile
import wave
import zipfile

REQUIRED = {
    "ñandú": {"Rhea americana", "Rhea pennata"},
    "pingüino": {"Spheniscus", "Aptenodytes", "Pygoscelis", "Eudyptes", "Eudyptula", "Megadyptes"},
    "flamenco": {"Phoenicopterus", "Phoenicoparrus", "Phoeniconaias"},
    "tucán toco": {"Ramphastos toco"},
    "ibis escarlata": {"Eudocimus ruber"},
    "bandurria austral": {"Theristicus melanopis"},
    "tero": {"Vanellus chilensis"},
}


def load_catalog(assets):
    records = []
    known = set()
    hashes = set()
    for manifest in sorted(assets.glob("catalog-*/manifest.json")):
        for row in json.loads(manifest.read_text(encoding="utf-8-sig")):
            for field in ("id", "name", "scientific", "filename", "author", "license",
                          "source", "attribution", "modifications"):
                if not isinstance(row.get(field), str) or not row[field].strip():
                    raise ValueError(f"{manifest}: missing {field} in {row.get('id')}")
            if not re.fullmatch(r"[a-zA-Z0-9_-]+", row["id"]):
                raise ValueError(f"Invalid archive identifier {row['id']}")
            license_text = row["license"].lower().replace("-", " ")
            if ("noncommercial" in license_text or "non-commercial" in license_text
                    or re.search(r"\b(nc|nd)\b", license_text)
                    or not any(token in license_text for token in
                               ("cc by", "cc0", "public domain", "dominio público", "cczero"))):
                raise ValueError(f"Unrecognised redistribution terms: {row['license']}")
            source = (manifest.parent / row["filename"]).resolve()
            if not source.is_relative_to(manifest.parent.resolve()):
                raise ValueError(f"Unexpected sample path {source}")
            raw = source.read_bytes()
            digest = hashlib.sha256(raw).hexdigest()
            if row.get("sha256") and row["sha256"].lower() != digest:
                raise ValueError(f"Audio digest differs from audited file: {source}")
            if row["id"] in known or row["scientific"].casefold() in known or digest in hashes:
                raise ValueError(f"Duplicate identifier, species or audio: {row['id']}")
            with wave.open(io.BytesIO(raw)) as wav:
                if wav.getnchannels() != 1 or wav.getsampwidth() != 2 or wav.getcomptype() != "NONE":
                    raise ValueError(f"Expected mono PCM16 in {source}")
                rate, frames = wav.getframerate(), wav.getnframes()
                pcm = wav.readframes(frames)
                if not 8000 <= rate <= 192000 or not .12 <= frames / rate <= 60:
                    raise ValueError(f"Unexpected rate or length in {source}")
                energy = sum(n * n for n, in struct.iter_unpack("<h", pcm))
                if len(pcm) != frames * 2 or math.sqrt(energy / frames) < 4:
                    raise ValueError(f"Empty, truncated or effectively silent file: {source}")
            known.update((row["id"], row["scientific"].casefold()))
            hashes.add(digest)
            records.append((dict(row, filename="audio/" + row["id"] + ".wav",
                                 sha256=digest, sample_rate=rate, frames=frames), source))
    if not records:
        raise ValueError(f"No audited recordings found under {assets}")
    return sorted(records, key=lambda item: item[0]["id"])


def write_entry(bank, name, data):
    info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
    info.compress_type = zipfile.ZIP_DEFLATED
    bank.writestr(info, data)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("assets", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--strict", action="store_true")
    args = parser.parse_args()
    records = load_catalog(args.assets)
    taxa = {row["scientific"] for row, _ in records}
    missing = [label for label, options in REQUIRED.items()
               if not any(s in options or s.split()[0] in options for s in taxa)]
    print(f"{len(records)} distinct species. Missing required birds: {', '.join(missing) or 'none'}")
    if args.strict and (len(taxa) < 50 or missing):
        raise SystemExit("Incomplete catalogue")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=args.output.parent, delete=False) as tmp:
        temp_path = Path(tmp.name)
    try:
        with zipfile.ZipFile(temp_path, "w") as bank:
            rows = [row for row, _ in records]
            write_entry(bank, "catalog.json", json.dumps(rows, ensure_ascii=False, indent=2).encode())
            credits = ["Dengue Birds — créditos por grabación",
                       "Cada muestra conserva los términos indicados en su ficha. "
                       "Cada adaptación ShareAlike se ofrece por separado bajo la licencia indicada.", ""]
            for row, source in records:
                write_entry(bank, row["filename"], source.read_bytes())
                if row["license"].upper().startswith("CC"):
                    notice = "\n".join((row["name"] + " (" + row["scientific"] + ")",
                                        row["filename"], row["attribution"], row["source"],
                                        row["license"], row.get("licenseUrl", row.get("license_url", "")),
                                        row["modifications"], "SHA-256: " + row["sha256"]))
                    write_entry(bank, "licenses/" + row["id"] + ".txt", notice.encode())
                credits.extend([f"{row['name']} ({row['scientific']}) — {row['filename']}",
                                row["attribution"], f"Autor: {row['author']}", f"Fuente: {row['source']}",
                                f"Licencia de la muestra incluida: {row['license']}",
                                f"Cambios: {row['modifications']}", f"SHA-256: {row['sha256']}", ""])
            write_entry(bank, "CREDITS.txt", "\n".join(credits).encode())
        os.replace(temp_path, args.output)
    finally:
        temp_path.unlink(missing_ok=True)


if __name__ == "__main__":
    main()
