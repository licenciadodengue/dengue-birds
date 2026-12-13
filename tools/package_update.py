"""Stage the background worker for the supported update platforms."""
from importlib import metadata
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SOURCE = Path(__file__).with_name("update-worker.py")


def windows_helper():
    work = ROOT / "work/updater"
    workspace = work / "build"
    # Build from the exact worker source used to ship this release.
    subprocess.run([
        sys.executable, "-m", "PyInstaller", "--noconfirm", "--onefile", "--windowed",
        "--log-level", "WARN", "--name", "DengueUpdate", "--distpath", str(work),
        "--workpath", str(workspace), "--specpath", str(workspace), str(SOURCE),
        "--icon", str(ROOT / "assets/icon.png"),
    ], check=True, env={**os.environ, "PYTHONHASHSEED": "0", "SOURCE_DATE_EPOCH": "0"})
    helper = work / "DengueUpdate.exe"
    if not helper.is_file():
        raise RuntimeError("The Windows update worker was not built")
    audit_helper(helper)
    windows_notices(helper.parent)
    return helper


def audit_helper(helper):
    # The standard PE audit cannot inspect DLLs stored in the frozen overlay.
    from PyInstaller.archive.readers import CArchiveReader

    locations = re.compile(rb"(?i)[A-Z]:[\\/]Users[\\/][^\\/\s\x00]+")
    archive = CArchiveReader(str(helper))
    for name in archive.toc:
        if name.endswith((".dll", ".pyd", ".exe")):
            data = archive.extract(name)
            if locations.search(data) or locations.search(data.decode("utf-16-le", errors="ignore").encode("utf-8")):
                raise ValueError(f"Private build profile in updater dependency {name}")


def windows_notices(destination):
    python_license = Path(sys.base_prefix) / "LICENSE.txt"
    pyinstaller_files = metadata.files("pyinstaller")
    pyinstaller_license = next(path.locate() for path in pyinstaller_files if path.name == "COPYING.txt")
    output = destination / "UPDATER-NOTICES.txt"
    output.write_bytes(b"CPython runtime\n\n" + python_license.read_bytes() +
                       b"\n\nPyInstaller bootloader\n\n" + pyinstaller_license.read_bytes())
    return output


def stage_update_worker(platform, destinations):
    if platform == "windows":
        source, name = windows_helper(), "DengueUpdate.exe"
    else:
        source, name = SOURCE, "dengue-update.py"
    for destination in destinations:
        destination.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination / name)
        if platform == "windows":
            shutil.copyfile(source.with_name("UPDATER-NOTICES.txt"), destination / "UPDATER-NOTICES.txt")
