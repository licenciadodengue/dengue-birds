"""Render every recording through the shipped VST3 with Pedalboard and NumPy.

Usage: python tests/render_vst3.py "/path/to/Dengue Birds.vst3" [--json results.json]
The supplied bundle must have its Resources/Dengue Birds.bank. This test runs
without an audio device or GUI and does not install or modify the instrument.
"""

import argparse
import hashlib
import io
import json
import platform
import sys
from pathlib import Path
import wave
import zipfile

import numpy as np
from pedalboard import load_plugin


def check(condition, message):
    if not condition:
        raise ValueError(message)


def correlation(a, b):
    norm = np.sqrt(np.sum(a * a) * np.sum(b * b))
    return float(np.sum(a * b) / norm) if norm > 1e-14 else 0.0


def longest_silence(samples):
    silent = np.abs(samples) <= 1e-9
    edges = np.flatnonzero(np.diff(silent, prepend=False, append=False))
    return int(np.max(edges[1::2] - edges[::2], initial=0))


def detect_period(played, source, anchor, width, rate, name):
    # Track the loudest unmodified phrase. Do not assume that quiet margins of
    # the original recording belong to the repeating part of the call.
    needle = source[anchor:anchor + width]
    lo = max(width, int(0.03 * rate))
    region = played[anchor + lo:anchor + len(source) + width]
    fft_size = 1 << (region.size + width - 2).bit_length()
    cross = np.fft.irfft(np.fft.rfft(region, fft_size) *
                         np.fft.rfft(needle[::-1], fft_size), n=fft_size)
    dots = cross[width - 1:region.size]
    cumulative = np.concatenate(([0.0], np.cumsum(region * region)))
    norm = np.sqrt(np.maximum(cumulative[width:] - cumulative[:-width], 1e-15) * np.sum(needle * needle))
    scores = dots / norm
    period = lo + int(np.argmax(scores))
    check(scores.max() > 0.993, f"{name}: WAV phrase did not recur while MIDI was held")
    for lap in (1, 2):
        pos = anchor + lap * period
        check(correlation(played[pos:pos + width], needle) > 0.99,
              f"{name}: missing source phrase on repeat {lap}")
    return period


def check_recording(plugin, row, archive):
    name = row["name"]
    plugin.especie = name
    check(str(plugin.especie) == name, f"Host did not select {name}")
    payload = archive.read(row["filename"])
    check(hashlib.sha256(payload).hexdigest() == row["sha256"], f"Packaged WAV changed: {name}")
    with wave.open(io.BytesIO(payload)) as wav:
        check(wav.getsampwidth() == 2 and wav.getnchannels() == 1, f"Unexpected WAV: {name}")
        rate, count = wav.getframerate(), wav.getnframes()
        source = np.frombuffer(wav.readframes(count), dtype="<i2").astype(np.float64) / 32768

    margin = round(0.030 * rate)
    active = np.flatnonzero(np.abs(source) > 0.025 * np.abs(source).max())
    start = max(margin, int(active[0]))
    end = int(active[-1]) - margin
    width = min(round(0.025 * rate), (end - start) // 2)
    check(width >= 32, f"{name}: no interior vocal phrase to compare")
    segments = source[start:start + ((end - start) // width) * width].reshape(-1, width)
    anchor = start + int(np.argmax(np.sum(segments * segments, axis=1))) * width

    # Release after more than three file durations, within a 256-frame host
    # block. A renderer that simply stops at the original EOF fails here.
    off = ((3 * count + anchor + width + 255) // 256) * 256 + 83
    duration = (off + rate * 0.15) / rate
    midi = [(bytes([0x90, 60, 127]), 0.0), (bytes([0x80, 60, 0]), off / rate)]
    output = plugin.process(midi, duration, rate, num_channels=2, buffer_size=256, reset=True)
    check(output.shape[0] == 2 and np.isfinite(output).all(), f"Invalid stereo output: {name}")
    peak = float(np.abs(output).max())
    check(0.0003 < peak <= 1.0001, f"Silent or over-range render: {name} ({peak})")
    check(np.allclose(output[0], output[1], atol=2e-5), f"Unexpected dry stereo difference: {name}")
    played = output[0].astype(np.float64)
    source_match = correlation(played[start:end], source[start:end])
    check(source_match > 0.995, f"{name}: initial render does not match its WAV ({source_match:.5f})")

    period = detect_period(played, source, anchor, width, rate, name)
    cycle = played[anchor + period:anchor + 2 * period]
    next_cycle = played[anchor + 2 * period:anchor + 3 * period]
    check(correlation(cycle, next_cycle) > 0.995, f"{name}: changing or missing sustained cycle")
    gap = longest_silence(cycle)
    check(gap <= max(longest_silence(source), round(0.002 * rate)), f"{name}: added silent gap {gap} frames")

    # Inside a smooth splice the slope can come from both recordings being
    # mixed. Allow either source slope and a small gain-ramp contribution.
    # A jump significantly larger than both is introduced by the sampler.
    limit = min(count, 2 * period)
    slopes = np.abs(np.diff(source, prepend=0.0))
    measured = np.abs(np.diff(played[period - 1:limit]))
    allowance = slopes[period:limit] + slopes[:limit - period] + 0.015
    excess = float(np.max(measured - allowance, initial=0.0))
    check(excess < 0.001, f"{name}: discontinuity at the loop splice ({excess:.5f})")
    check(np.max(np.abs(played[off + round(0.10 * rate):])) < 1e-5, f"{name}: voice stuck after note-off")
    return {"id": row["id"], "name": name, "scientific": row["scientific"],
            "peak": peak, "correlation": source_match, "period_frames": period,
            "maximum_splice_excess": excess, "maximum_digital_silence_frames": gap,
            "samples": count, "rate": rate, "pcm_sha256": row["sha256"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--json", type=Path, help="Save the per-species MIDI render results")
    args = parser.parse_args()
    bundle = args.bundle.resolve()
    check(bundle.is_dir() and bundle.suffix == ".vst3", f"Expected a VST3 bundle: {bundle}")
    target = bundle
    if sys.platform == "win32":
        # Pedalboard's Windows scanner accepts the native module inside the
        # complete Steinberg bundle; its sibling Resources stay in place.
        architectures = {"AMD64": "x86_64-win", "ARM64": "arm64-win", "X86": "x86-win"}
        native = architectures[platform.machine().upper()]
        target = bundle / "Contents" / native / bundle.name
        check(target.is_file(), f"Missing native VST3 module: {target}")
    plugin = load_plugin(str(target))
    check(plugin.is_instrument and plugin.name == "Dengue Birds", f"Unexpected plug-in: {plugin.name}")
    with zipfile.ZipFile(bundle / "Contents/Resources/Dengue Birds.bank") as archive:
        rows = json.loads(archive.read("catalog.json"))
        names = [row["name"] for row in rows]
        choices = list(plugin.parameters["especie"].valid_values)
        check(len(names) > 0 and choices == names,
              f"VST3 species differ from bank: {len(choices)} visible, {len(names)} expected")
        for parameter in ("salida", "tono"):
            setattr(plugin, parameter, 1.0)
        for parameter in ("saturacion", "eco", "espacio"):
            setattr(plugin, parameter, 0.0)
        silence = plugin.process([], 0.075, 44100.0, num_channels=2, buffer_size=256, reset=True)
        check(np.max(np.abs(silence)) < 1e-6, "The instrument sounded before receiving MIDI")
        results = [check_recording(plugin, row, archive) for row in rows]
    report = {"plugin": plugin.name, "format": "VST3", "species_count": len(results),
              "minimum_correlation": min(row["correlation"] for row in results),
              "silent_without_midi": True, "recordings": results}
    print(f'{plugin.name}: {len(results)} real VST3 MIDI renders; minimum PCM correlation '
          f'{report["minimum_correlation"]:.6f}')
    if args.json:
        args.json.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

