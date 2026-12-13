"""Pack a tested Windows or Linux build with the bank and corresponding sources."""

import argparse
import json
from pathlib import Path
import re
from tempfile import NamedTemporaryFile
from zipfile import ZIP_DEFLATED, ZipFile
from check_release_privacy import inspect_archive
from package_update import SOURCE, windows_helper

ROOT = Path(__file__).resolve().parents[1]
BANK = "Dengue Birds.bank"
PLATFORMS = {
    "windows": ("Windows-x64", "Dengue Birds.exe", "x86_64-win", "Dengue Birds.vst3"),
    "linux": ("Linux-x86_64", "Dengue Birds", "x86_64-linux", "Dengue Birds.so"),
}


def source_files():
    for name in ("CMakeLists.txt", "README.md", "LICENSE.txt"):
        yield ROOT / name
    for directory in ("src", "tools", "tests", "assets", "docs/licenses", "material"):
        for path in sorted((ROOT / directory).rglob("*")):
            if path.is_file() and "__pycache__" not in path.parts:
                yield path


def package(platform, build, output):
    name, executable, architecture, module = PLATFORMS[platform]
    release = build / "DengueBirds_artefacts" / "Release"
    standalone = release / "Standalone"
    bundle = release / "VST3" / "Dengue Birds.vst3"
    resources = bundle / "Contents" / "Resources"
    if not (bundle / "Contents" / architecture / module).is_file():
        raise ValueError(f"Missing {name} VST3 binary")
    content = (resources / "moduleinfo.json").read_text(encoding="utf-8-sig")
    version = re.search(r'^  "Version": "(\d+\.\d+\.\d+)",?$', content, re.MULTILINE)
    manifest = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    if not version or f"VERSION {version[1]} " not in manifest:
        raise ValueError(f"{name} VST3 and source versions differ")
    if (standalone / BANK).read_bytes() != (resources / BANK).read_bytes():
        raise ValueError("Standalone and VST3 have different banks")
    helper = windows_helper() if platform == "windows" else SOURCE
    helper_name = "DengueUpdate.exe" if platform == "windows" else "dengue-update.py"
    output.mkdir(parents=True, exist_ok=True)
    target = output / f"Dengue-Birds-{version[1]}-{name}.zip"
    with NamedTemporaryFile(dir=output, prefix="birds-", suffix=".tmp", delete=False) as temporary:
        draft = Path(temporary.name)
    try:
        with ZipFile(draft, "w", ZIP_DEFLATED, compresslevel=5) as archive:
            for filename in (executable, BANK):
                archive.write(standalone / filename, Path(name) / filename)
            archive.write(helper, Path(name) / helper_name)
            archive.write(helper, Path(name) / bundle.name / "Contents" / "Resources" / helper_name)
            if platform == "windows":
                for destination in (Path(name), Path(name) / bundle.name / "Contents" / "Resources"):
                    archive.write(helper.with_name("UPDATER-NOTICES.txt"), destination / "UPDATER-NOTICES.txt")
            for file in sorted(bundle.rglob("*")):
                if file.is_file():
                    archive.write(file, Path(name) / file.relative_to(bundle.parent))
            for filename in ("README.md", "LICENSE.txt"):
                archive.write(ROOT / filename, Path(name) / filename)
            for license_file in sorted((ROOT / "docs" / "licenses").iterdir()):
                archive.write(license_file, Path(name) / license_file.relative_to(ROOT))
            for license_file in sorted((ROOT / "assets" / "brand").glob("*OFL*.txt")):
                archive.write(license_file, Path(name) / "docs" / "licenses" / license_file.name)
            archive.write(ROOT / "assets/i18n/BIRD-NAMES-CREDITS.txt", Path(name) / "docs/BIRD-NAMES-CREDITS.txt")
            with ZipFile(standalone / BANK) as bank:
                audit = bank.read("catalog.json")
                if len(json.loads(audit)) != 65:
                    raise ValueError("The release bank must contain 65 birds")
                archive.writestr(f"{name}/AUDITORIA.json", audit)
                archive.writestr(f"{name}/CREDITOS.txt", bank.read("CREDITS.txt"))
            for path in source_files():
                archive.write(path, Path("Fuentes") / path.relative_to(ROOT))
        with ZipFile(draft) as archive:
            inspect_archive(archive)
        draft.replace(target)
    finally:
        draft.unlink(missing_ok=True)
    print(target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--platform", choices=PLATFORMS, default="windows")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build")
    parser.add_argument("--output", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    package(args.platform, args.build_dir, args.output)


if __name__ == "__main__":
    main()
