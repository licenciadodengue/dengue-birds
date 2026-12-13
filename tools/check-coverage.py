"""Run the native tests and enforce full LLVM coverage for instrument source."""

import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def verify(data, source):
    metrics = ("lines", "regions", "functions", "branches")
    totals = {metric: [0, 0] for metric in metrics}
    source = source / "src"
    required = {path.resolve() for path in source.glob("*.cpp")}
    seen = set()
    gaps = []
    for unit in data["data"]:
        for item in unit["files"]:
            path = Path(item["filename"]).resolve()
            if not path.is_relative_to(source):
                continue
            seen.add(path)
            for metric in metrics:
                counts = item["summary"][metric]
                covered, count = counts["covered"], counts["count"]
                totals[metric][0] += covered
                totals[metric][1] += count
                if covered != count:
                    gaps.append(f"{path.name} {metric} {covered}/{count}")
    missing = sorted(path.name for path in required - seen)
    for metric, (covered, count) in totals.items():
        print(f"{metric}: {covered}/{count}")
        if not count:
            gaps.append(f"{metric}: no measurements")
    for gap in gaps:
        print(gap)
    for name in missing:
        print(f"{name}: missing LLVM instrumentation")
    if gaps or missing:
        raise SystemExit("Birds requires 100% on each LLVM metric")


def main():
    root, build, ctest, cov, profdata, host, model, config = sys.argv[1:]
    with TemporaryDirectory(dir=build, prefix="birds-coverage-") as directory:
        profiles = Path(directory)
        env = dict(os.environ, LLVM_PROFILE_FILE=str(profiles / "%p.profraw"))
        tests = subprocess.run(
            [ctest, "--test-dir", build, "-C", config, "--output-on-failure",
             "-R", "^(desktop_updates|birds_(audio|editor|catalog_acceptance|species_models|bank_locations))$"],
            env=env,
        )
        merged = profiles / "merged.profdata"
        subprocess.run(
            [profdata, "merge", "--sparse", "-o", str(merged),
             *map(str, sorted(profiles.glob("*.profraw")))],
            check=True,
        )
        exported = subprocess.check_output(
            [cov, "export", host, "-object", model, "-instr-profile", str(merged)]
        )
        if report := os.environ.get("BIRDS_COVERAGE_REPORT"):
            Path(report).write_bytes(exported)
        tests.check_returncode()
        verify(json.loads(exported), Path(root).resolve())


if __name__ == "__main__":
    main()
