"""Check the opening accent of each field recording against the credited input.

Compare the strongest short-time vocal-band energy in the opening 50 ms with
the 95th percentile of the original phrase. Both measurements use the same
band, window and reference. Compensate any increase in peak gain before
measuring the edit, so turning up the whole recording cannot pass the test.
"""
import argparse
import io
import json
from pathlib import Path
import wave
import zipfile

import numpy as np


def signal(archive, row):
    with wave.open(io.BytesIO(archive.read(row["filename"]))) as wav:
        rate = wav.getframerate()
        samples = np.frombuffer(wav.readframes(wav.getnframes()), dtype="<i2")
    return samples.astype(np.float64) / 32768, rate


def band_power(samples, rate, low, high):
    width = round(0.016 * rate)
    hop = round(0.002 * rate)
    frames = np.lib.stride_tricks.sliding_window_view(samples, width)[::hop]
    frequencies = np.fft.rfftfreq(width, 1.0 / rate)
    band = (frequencies >= low) & (frequencies <= high)
    fft = np.fft.rfft(frames * np.hanning(width))
    energy = np.sum(np.abs(fft[:, band]) ** 2, axis=1)
    # Measure when the entire analysis window has elapsed.
    times = (np.arange(len(energy)) * hop + width) / rate
    return times, energy


def measure(old, new, rate, low, high):
    before_t, before = band_power(old, rate, low, high)
    old_peak = float(np.max(np.abs(old)))
    new_peak = float(np.max(np.abs(new)))
    if min(old_peak, new_peak) == 0:
        raise ValueError("Silent source or edit")
    new = new * min(1.0, old_peak / new_peak)
    after_t, after = band_power(new, rate, low, high)
    reference = np.percentile(before, 95)
    def metrics(t, power):
        db = 10.0 * np.log10(np.maximum(power, 1e-16) / reference)
        early = float(np.max(db[t <= 0.050]))
        prominent = np.flatnonzero(db >= -3)
        first = round(float(t[prominent[0]]) * 1000, 1) if len(prominent) else None
        return round(early, 2), first
    before_db, before_ms = metrics(before_t, before)
    after_db, after_ms = metrics(after_t, after)
    return dict(before_db=before_db, after_db=after_db,
                before_ms=before_ms, after_ms=after_ms)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("edited", type=Path)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    results = []
    with zipfile.ZipFile(args.original) as old, zipfile.ZipFile(args.edited) as new:
        originals = {r["id"]: r for r in json.loads(old.read("catalog.json"))}
        edits = {r["id"]: r for r in json.loads(new.read("catalog.json"))}
        if originals.keys() != edits.keys():
            raise ValueError("Species inventory differs")
        for key, row in originals.items():
            a, rate = signal(old, row)
            b, new_rate = signal(new, edits[key])
            if rate != new_rate:
                raise ValueError(f"Sample rate changed: {key}")
            field = row["fieldEdit"]
            result = measure(a, b, rate, field["low_hz"], field["high_hz"])
            results.append(dict(id=key, **result))
    if args.report:
        args.report.write_text(json.dumps(results, indent=2)+"\n", encoding="utf-8")
    weak = [r for r in results if r["after_db"] < -6]
    print(f"{len(results)-len(weak)}/{len(results)} accents within 6 dB of the original phrase's upper range in 50 ms")
    print("Median opening / reference (dB):", np.median([r["before_db"] for r in results]), "->", np.median([r["after_db"] for r in results]))
    if weak:
        raise ValueError("Quiet opening(s): " + ", ".join(f"{r['id']} ({r['after_db']} dB)" for r in weak))

if __name__ == "__main__":
    main()

