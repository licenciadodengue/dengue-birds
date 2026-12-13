"""Reproduce the key-on accents from the Dengue Birds 0.2.0 mono PCM16 recordings.

The release ZIP includes the exact input and its per-recording credits at
Fuentes/material/Dengue Birds input.bank. From the extracted Fuentes directory:

    python tools/prepare_field_audio.py --apply
    python tools/prepare_field_audio.py --report work/audio/accent/qa.json
    python tools/pack.py assets "build/bank/Dengue Birds.bank" --strict

You may pass the 0.2.0 bank as a positional argument. Without --apply, this
command verifies the WAVs, notices and manifests against a fresh render. NumPy
is used for sample comparisons and the optional musical-accent measurements.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import tempfile
import wave
import zipfile

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
EDITION = "0.2.1"
EPS = 1e-16


def digest(data):
    return hashlib.sha256(data).hexdigest()


def json_bytes(value):
    return (json.dumps(value, ensure_ascii=False, indent=2) + "\n").encode("utf-8")


def atomic_write(path, data):
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as file:
        temporary = Path(file.name)
        try:
            file.write(data)
        except BaseException:
            file.close()
            temporary.unlink(missing_ok=True)
            raise
    try:
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def decode(raw):
    with wave.open(io.BytesIO(raw)) as reader:
        if (reader.getnchannels(), reader.getsampwidth(), reader.getcomptype()) != (1, 2, "NONE"):
            raise ValueError("Expected mono PCM16")
        samples = np.frombuffer(reader.readframes(reader.getnframes()), dtype="<i2")
        return samples, reader.getframerate()


def encode(pcm, rate):
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as writer:
        writer.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        writer.writeframes(pcm.astype("<i2", copy=False).tobytes())
    return buffer.getvalue()


def render(pcm, rate, edit):
    # Move the key-on to a zero crossing inside the characteristic syllable. A
    # held note still traces the complete cycle with the original inter-call
    # intervals. The original faded wrap remains continuous inside the cycle.
    split = edit["start_frame"]
    fade = round(edit["edge_fade_ms"] * rate / 1000)
    if not (0 < split < len(pcm) and 2 <= fade < len(pcm)//2):
        raise ValueError(f"Invalid accent for {edit['id']}")
    shifted = np.concatenate((pcm[split:], pcm[:split]))
    result = shifted.copy()
    taper = np.sin(np.linspace(0, np.pi/2, fade))**2
    result[:fade] = np.rint(shifted[:fade] * taper)
    result[-fade:] = np.rint(shifted[-fade:] * taper[::-1])
    if result[0] != 0 or result[-1] != 0:
        raise ValueError(f"Loop discontinuity: {edit['id']}")
    if not np.array_equal(result[fade:-fade], shifted[fade:-fade]):
        raise ValueError(f"Interior PCM changed: {edit['id']}")
    return result


def energy_envelope(samples, rate, low, high):
    # Window-start times provide a consistent comparison of the two key-ons.
    # Remove the stationary noise estimate per bin and measure the remaining
    # energy in the reviewed song band. A 12 ms bound excludes isolated ticks.
    width, step = round(.014 * rate), round(.001 * rate)
    frames = np.lib.stride_tricks.sliding_window_view(samples.astype(float) / 32768, width)[::step]
    freq = np.fft.rfftfreq(width, 1/rate)
    band = (freq >= low) & (freq <= high)
    power = abs(np.fft.rfft(frames * np.hanning(width))[:, band])**2
    voice = np.maximum(0, power - .8 * np.quantile(power, .15, axis=0)).sum(axis=1)
    roll_width = round(.012 * rate / step)
    return np.convolve(voice, np.ones(roll_width)/roll_width, "valid"), step/rate


def measure(original, edited, rate, record, edit):
    low, high = record["fieldEdit"]["low_hz"], record["fieldEdit"]["high_hz"]
    before, hop = energy_envelope(original, rate, low, high)
    after, _ = energy_envelope(edited, rate, low, high)
    width = max(1, round(.045/hop))
    ref = before.max()
    threshold = .75 * ref

    def latency(energy):
        idx = np.flatnonzero(energy >= threshold)
        return None if not len(idx) else round(float(idx[0] * hop * 1000), 2)

    def db(value):
        return round(float(10*np.log10(max(float(value), EPS))), 3)

    fade = round(edit["edge_fade_ms"] * rate / 1000)
    return dict(attack_gain_db=db(after[0]/max(before[0], EPS)),
                before_key_on_db_relative_peak=db(before[0]/ref),
                after_key_on_db_relative_peak=db(after[0]/ref),
                before_45ms_db_relative_peak=db(before[:width].mean()/ref),
                after_45ms_db_relative_peak=db(after[:width].mean()/ref),
                before_75pct_ms=latency(before), after_75pct_ms=latency(after),
                source_duration_s=round(len(original)/rate, 6),
                pcm_frames=len(edited), unchanged_interior_frames=len(edited)-2*fade,
                gain_db=0, wrap_step_pcm=int(edited[0])-int(edited[-1]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_bank", type=Path, nargs="?", default=ROOT / "material" / "Dengue Birds input.bank")
    parser.add_argument("--assets", type=Path, default=ROOT / "assets")
    parser.add_argument("--plan", type=Path, default=Path(__file__).with_name("field_audio_edits.json"))
    parser.add_argument("--report", type=Path)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    plan = json.loads(args.plan.read_text("utf8"))
    if digest(args.input_bank.read_bytes()) != plan["input_bank_sha256"]:
        raise ValueError("Input differs from the documented 0.2.0 bank")
    edits = {item["id"]: item for item in plan["edits"]}
    writes, seen, report = {}, set(), {}
    with zipfile.ZipFile(args.input_bank) as archive:
        source = {row["id"]: row for row in json.loads(archive.read("catalog.json"))}
        if set(edits) != set(source) or len(edits) != len(plan["edits"]):
            raise ValueError("Plan and baseline have different recordings")
        for manifest in sorted(args.assets.glob("catalog-*/manifest.json")):
            rows = json.loads(manifest.read_text("utf-8-sig"))
            for row in rows:
                key = row["id"]
                base = source[key]
                edit = edits[key]
                for field in ("author", "license", "source", "scientific", "attribution", "fieldEdit"):
                    if row[field] != base[field]:
                        raise ValueError(f"Changed source, rights or acquisition record for {key}: {field}")
                original = archive.read(base["filename"])
                if digest(original) != base["sha256"] or key in seen:
                    raise ValueError(f"Invalid input or repeated identifier: {key}")
                seen.add(key)
                pcm, rate = decode(original)
                if edit["sample_rate"] != rate or edit["frames"] != len(pcm):
                    raise ValueError(f"Unexpected input sample dimensions: {key}")
                rendered = render(pcm, rate, edit)
                data = encode(rendered, rate)
                sha = digest(data)
                path = manifest.parent / row["filename"]
                current = digest(path.read_bytes())
                prior = row.get("accentEdit", {})
                known = (prior.get("edition") == EDITION and prior.get("inputWavSha256") == base["sha256"]
                         and current == row.get("sha256"))
                if current not in (base["sha256"], sha) and not known:
                    raise ValueError(f"Unrecognized prior state of {path}")
                writes[path] = data
                seconds = edit["start_frame"] / rate
                recipe = (f"0.2.1: cycle the complete 0.2.0 phrase from frame {edit['start_frame']} "
                          f"({seconds:.6f} s) to put the selected call accent at note-on. "
                          f"Keep all {len(pcm)} frames and their original gain. "
                          f"Apply complementary {edit['edge_fade_ms']:.1f} ms half-cosine edge fades.")
                row["modifications"] = base["modifications"] + " " + recipe
                row["accentEdit"] = dict(edition=EDITION, inputWavSha256=base["sha256"],
                                         **{k:v for k,v in edit.items() if k != "id"})
                row["sha256"] = sha
                if "rms_dbfs" in row:
                    row["rms_dbfs"] = round(float(10*np.log10(np.mean((rendered.astype(float)/32768)**2))), 2)
                if args.report:
                    report[key] = measure(pcm, rendered, rate, base, edit)
                sidecar = path.with_suffix(".LICENSE.txt")
                if sidecar.exists():
                    # The baseline notice contains the previous field-edit record.
                    field_note = base["modifications"].split("Field-call edit:")[-1].strip()
                    writes[sidecar] = (row["attribution"] + "\nField-call edit: " + field_note
                                       + "\n" + recipe + "\n").encode("utf8")
            writes[manifest] = json_bytes(rows)
    if seen != set(edits):
        raise ValueError("Catalogue did not contain all reviewed voices")
    for path, data in writes.items():
        if args.apply:
            atomic_write(path, data)
        elif not path.exists() or path.read_bytes() != data:
            raise ValueError(f"{path} differs from the reproducible render")
    if args.report:
        atomic_write(args.report, json_bytes(report))
    print(f"{len(seen)} reproducible accents {'written' if args.apply else 'verified'}")


if __name__ == "__main__":
    main()
