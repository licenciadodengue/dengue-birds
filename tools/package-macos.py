"""Package and test the native VST3 and standalone that macOS users will extract."""
import argparse
import hashlib
import json
import platform
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile

from package_update import stage_macos_helper
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NAME = "Dengue Birds"


def sha256(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def inspect_bundle(bundle, version, arch):
    contents = bundle / "Contents"
    with (contents / "Info.plist").open("rb") as plist:
        metadata = plistlib.load(plist)
    if metadata["CFBundleShortVersionString"] != version:
        raise ValueError(f"Unexpected release version in {bundle.name}")
    executable = contents / "MacOS" / metadata["CFBundleExecutable"]
    subprocess.run(["codesign", "--verify", "--deep", "--strict", bundle], check=True)
    subprocess.run(["lipo", executable, "-verify_arch", arch], check=True)
    commands = subprocess.check_output(["otool", "-l", executable], text=True)
    if not re.search(r"^\s*minos 15\.0(?:\.0)?\s*$", commands, re.MULTILINE):
        raise ValueError(f"Unexpected deployment target in {bundle.name}")
    return executable


def add_credits(stage, bank):
    with zipfile.ZipFile(bank) as archive:
        rows = json.loads(archive.read("catalog.json"))
        (stage / "AUDITORIA.json").write_bytes(archive.read("catalog.json"))
        (stage / "CREDITOS.txt").write_bytes(archive.read("CREDITS.txt"))
        for row in rows:
            if hashlib.sha256(archive.read(row["filename"])).hexdigest() != row["sha256"]:
                raise ValueError(f"Audio hash mismatch for {row['id']}")
            if row["license"].upper().startswith("CC"):
                notice = archive.read(f"licenses/{row['id']}.txt")
                if row["attribution"].encode() not in notice or row["sha256"].encode() not in notice:
                    raise ValueError(f"Missing attribution for {row['id']}")
    shutil.copy2(ROOT / "LICENSE.txt", stage)
    shutil.copy2(ROOT / "README.md", stage)
    shutil.copytree(ROOT / "docs/licenses", stage / "licenses")
    shutil.copy2(ROOT / "assets/i18n/BIRD-NAMES-CREDITS.txt", stage)
    return len(rows)


def smoke_app(executable):
    with subprocess.Popen([executable], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as proc:
        try:
            status = proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
        else:
            raise RuntimeError(f"Standalone closed during startup with status {status}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    arch = platform.machine()
    if sys.platform != "darwin" or arch not in ("arm64", "x86_64"):
        parser.error("Run on a native macOS runner")
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    version = re.search(r"project\(DengueBirds VERSION ([0-9.]+) LANGUAGES", cmake).group(1)
    build = args.build.resolve()
    product = build / "DengueBirds_artefacts/Release"
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    label = f"Dengue-Birds-{version}-macOS-{arch}"
    archive = dist / (label + ".zip")
    receipt = dist / (label + ".json")
    if archive.exists() or receipt.exists():
        raise FileExistsError(f"Release already exists for {label}")
    with tempfile.TemporaryDirectory(dir=dist) as tmp:
        work = Path(tmp)
        stage = work / label
        stage.mkdir()
        bundles = []
        for fmt, suffix in (("VST3", ".vst3"), ("Standalone", ".app")):
            bundle = stage / (NAME + suffix)
            shutil.copytree(product / fmt / bundle.name, bundle, symlinks=True)
            bundles.append(bundle)
        stage_macos_helper(bundles)
        for bundle in bundles:
            subprocess.run(["codesign", "--force", "--timestamp=none", "--sign", "-", bundle], check=True)
        source_bank = build / "bank" / (NAME + ".bank")
        count = add_credits(stage, source_bank)
        revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
        subprocess.run(["git", "archive", "--format=zip", "--prefix=Fuentes/",
                        "--output", str(stage / "Fuentes.zip"), revision, "--", "CMakeLists.txt",
                        "LICENSE.txt", "README.md", ".gitlab-ci.yml", "assets", "docs", "material",
                        "src", "tests", "tools"], cwd=ROOT, check=True)
        (stage / "INSTALACION.txt").write_text(
            f"{NAME} {version} para macOS 15 o posterior ({arch}). Firma ad hoc.\n"
            "Descomprimí el ZIP. Abrí Dengue Birds.app para tocar el instrumento.\n"
            "Para usarlo en tu DAW, copiá Dengue Birds.vst3 completo en "
            "~/Library/Audio/Plug-Ins/VST3 y volvé a escanear los plugins.\n",
            encoding="utf-8")
        candidate = work / archive.name
        subprocess.run(["ditto", "-c", "-k", "--keepParent", stage, candidate], check=True)
        extracted = work / "extracted"
        subprocess.run(["ditto", "-x", "-k", candidate, extracted], check=True)
        delivered = extracted / label
        bank_hash = sha256(source_bank)
        plugin = delivered / (NAME + ".vst3")
        for bundle in (plugin, delivered / (NAME + ".app")):
            executable = inspect_bundle(bundle, version, arch)
            if sha256(bundle / "Contents/Resources" / source_bank.name) != bank_hash:
                raise ValueError(f"Unexpected packaged bank in {bundle.name}")
            if bundle.suffix == ".app":
                smoke_app(executable)
        report_path = work / "midi.json"
        subprocess.run([sys.executable, str(ROOT / "tests/render_vst3.py"), str(plugin),
                        "--json", str(report_path)], check=True)
        midi = json.loads(report_path.read_bytes())
        if not midi["silent_without_midi"] or midi["species_count"] != count:
            raise ValueError("MIDI results do not cover the delivered bank")
        result = {"file": archive.name, "version": version, "architecture": arch,
                  "sourceCommit": revision, "bytes": candidate.stat().st_size,
                  "sha256": sha256(candidate), "bankSha256": bank_hash, "midi": midi}
        report_path.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        candidate.rename(archive)
        report_path.rename(receipt)
    print(archive.name, result["sha256"])


if __name__ == "__main__":
    main()
