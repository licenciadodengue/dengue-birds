"""Background update worker for the official desktop applications."""
import argparse
from contextlib import contextmanager
import errno
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import platform
import plistlib
import re
import shutil
import stat
import subprocess
import tarfile
import tempfile
import time
from urllib.error import HTTPError
from urllib.request import HTTPRedirectHandler, Request, build_opener
import zipfile

SITE = "https://licenciadodengue.com"
PRODUCTS = {"voz": "Dengue Voz", "power": "Dengue Power", "birds": "Dengue Birds", "lab": "DengueLab"}
MAC_ARCHITECTURES = {"macos-arm64": "arm64", "macos-x86_64": "x86_64"}
MACH_HEADERS = {"arm64": bytes.fromhex("cffaedfe0c000001"), "x86_64": bytes.fromhex("cffaedfe07000001")}
VERSION = re.compile(r"(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})")
SHA256 = re.compile(r"[0-9a-f]{64}")
MAX_ARCHIVE = 256 * 1024 * 1024
MAX_UNPACKED = 768 * 1024 * 1024


def version_tuple(value):
    if not isinstance(value, str) or VERSION.fullmatch(value) is None:
        raise ValueError("Invalid version")
    return tuple(map(int, value.split(".")))


def archive_name(product, target_platform, version):
    if target_platform in MAC_ARCHITECTURES:
        return f"Dengue-{product.capitalize()}-{version}-macOS-{MAC_ARCHITECTURES[target_platform]}.zip"
    if product == "lab":
        suffix = {"windows-x64": "windows-x64.zip", "linux-x64": "linux-x86_64.tar.gz"}
        return f"Dengue-Lab-{version}-{suffix[target_platform]}"
    suffix = {"windows-x64": "Windows-x64.zip", "linux-x64": "Linux-x86_64.zip"}
    return f"Dengue-{product.capitalize()}-{version}-{suffix[target_platform]}"


def parse_release(data, product, target_platform):
    record = json.loads(data.decode("utf-8", errors="strict"))
    if not isinstance(record, dict) or type(record.get("schema")) is not int or record["schema"] != 1:
        raise ValueError("Unsupported update feed")
    version = record.get("version")
    version_tuple(version)
    filename = archive_name(product, target_platform, version)
    size = record.get("bytes")
    checksum = record.get("sha256")
    if (record.get("file") != filename or type(size) is not int or not 0 < size <= MAX_ARCHIVE
            or not isinstance(checksum, str) or SHA256.fullmatch(checksum) is None):
        raise ValueError("Invalid package descriptor")
    return version, filename, size, checksum


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise HTTPError(req.full_url, code, msg, headers, fp)


def request(path):
    return build_opener(NoRedirect()).open(
        Request(SITE + path, headers={"User-Agent": "DengueUpdates/1", "Cache-Control": "no-cache"}),
        timeout=15,
    )


def fetch_release(product, target_platform):
    data = bytearray()
    deadline = time.monotonic() + 30
    with request(f"/updates/v1/{product}/{target_platform}.json") as response:
        while block := response.read1(8193 - len(data)):
            data.extend(block)
            if len(data) > 8192 or time.monotonic() > deadline:
                raise ValueError("Update feed exceeds its size or time limit")
    return parse_release(data, product, target_platform)


def fetch_archive(filename, size, checksum, destination):
    digest = hashlib.sha256()
    received = 0
    deadline = time.monotonic() + 240
    with request("/descargas/" + filename) as response, destination.open("xb") as output:
        while block := response.read1(64 * 1024):
            received += len(block)
            if received > size or time.monotonic() > deadline:
                raise ValueError("Package exceeds its size or time limit")
            digest.update(block)
            output.write(block)
    if received != size or digest.hexdigest() != checksum:
        raise ValueError("Package does not match the official descriptor")


def relative_name(name):
    relative = PurePosixPath(name)
    if (relative.is_absolute() or not relative.parts or relative.as_posix() != name.rstrip("/")
            or any(part in {".", ".."} or part.endswith((" ", ".")) or
                   any(c in part for c in '\\:<>"|?*') or any(ord(c) < 32 for c in part) or
                   part.split(".")[0].upper() in {"CON", "PRN", "AUX", "NUL", *(f"COM{i}" for i in range(1, 10)), *(f"LPT{i}" for i in range(1, 10))}
                   for part in relative.parts)):
        raise ValueError("Unsafe archive member")
    return relative


def extract_component(archive, name, stage, prefix=(), macos=False):
    if tarfile.is_tarfile(archive):
        with tarfile.open(archive, "r:gz") as package:
            links = extract_entries(
                ((i.name, i.size, i.mode, i.isdir(), i.isfile(), i) for i in package),
                package.extractfile, name, stage, allow_links=True,
            )
            for path, link in links:
                # PyInstaller creates relative aliases to shared libraries.
                # Materialize only aliases to regular files already extracted.
                target = path.parent.joinpath(*relative_name(link).parts)
                if not target.is_file():
                    raise ValueError("Unresolved library alias")
                path.parent.mkdir(parents=True, exist_ok=True)
                if path.exists():
                    raise ValueError("Conflicting library alias")
                path.symlink_to(link)
    else:
        with zipfile.ZipFile(archive) as package:
            aliases = []

            def describe(info):
                mode = info.external_attr >> 16
                kind = stat.S_IFMT(mode)
                return (info.filename, info.file_size, mode, info.is_dir(),
                        not info.is_dir() and kind in {0, stat.S_IFREG}, info)

            def regular_entries():
                for info in package.infolist():
                    if macos and stat.S_ISLNK(info.external_attr >> 16):
                        parts = relative_name(info.filename).parts
                        if parts[:len(prefix) + 1] == (*prefix, name):
                            if info.file_size > 4096:
                                raise ValueError("Library alias is too long")
                            aliases.append((stage.joinpath(*parts[len(prefix):]), package.read(info).decode("utf-8")))
                    else:
                        yield describe(info)

            if len(package.infolist()) > 10_000:
                raise ValueError("Too many archive members")
            extract_entries(regular_entries(), package.open, name, stage, prefix=prefix)
            add_macos_aliases(stage / name, aliases)
    return stage / name


def add_macos_aliases(bundle, aliases):
    bundle_root = bundle.resolve(strict=True)
    seen = set()
    validated = []
    for path, link in aliases:
        relative = PurePosixPath(link)
        locations = list(path.relative_to(bundle).parts[:-1])
        if relative.is_absolute() or not relative.parts or relative.as_posix() != link:
            raise ValueError("Unsafe library alias")
        for part in relative.parts:
            if part == "..":
                if not locations:
                    raise ValueError("Library alias escapes its bundle")
                locations.pop()
            else:
                relative_name(part)
                locations.append(part)
        name = str(path.relative_to(bundle)).casefold()
        if name in seen or path.exists() or path.is_symlink():
            raise ValueError("Conflicting library alias")
        seen.add(name)
        validated.append((path, link))
    for path, link in sorted(validated, key=lambda item: -len(item[0].parts)):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.symlink_to(link)
    for path, _ in validated:
        try:
            resolved = path.resolve(strict=True)
        except RuntimeError as error:
            raise ValueError("Cyclic library alias") from error
        except OSError as error:
            if error.errno != errno.ELOOP:
                raise
            raise ValueError("Cyclic library alias") from error
        if not resolved.is_relative_to(bundle_root):
            raise ValueError("Library alias escapes its bundle")


def extract_entries(entries, reader, name, stage, allow_links=False, prefix=()):
    extracted = 0
    seen = set()
    links = []
    for index, (raw_name, size, mode, is_dir, is_file, info) in enumerate(entries):
        if index >= 10_000:
            raise ValueError("Too many archive members")
        relative = relative_name(raw_name)
        if relative.parts[:len(prefix)] != prefix or len(relative.parts) <= len(prefix):
            continue
        relative = PurePosixPath(*relative.parts[len(prefix):])
        if relative.parts[0] != name:
            continue
        folded = relative.as_posix().casefold()
        if folded in seen:
            raise ValueError("Duplicate package member")
        seen.add(folded)
        path = stage.joinpath(*relative.parts)
        if allow_links and info.issym():
            links.append((path, info.linkname))
            continue
        if not (is_dir or is_file):
            raise ValueError("Non-regular package member")
        if is_dir:
            path.mkdir(parents=True, exist_ok=True)
            continue
        extracted += size
        if extracted > MAX_UNPACKED:
            raise ValueError("Extracted installation exceeds its size limit")
        path.parent.mkdir(parents=True, exist_ok=True)
        with reader(info) as source, path.open("xb") as output:
            shutil.copyfileobj(source, output, 1024 * 1024)
        if os.name != "nt":
            path.chmod(0o755 if mode & 0o111 else 0o644)
    replacement = stage / name
    if not replacement.exists():
        raise ValueError("Installation is missing from archive")
    return links


def installation(product, target_platform, running):
    name = PRODUCTS[product]
    if not running.is_absolute() or not running.is_file() or running.resolve() != running:
        raise ValueError("Installation must be a regular local path")
    if target_platform in MAC_ARCHITECTURES:
        names = {"Dengue Lab.app"} if product == "lab" else {name + ".vst3"}
        if product in {"birds", "power"}:
            names.add(name + ".app")
        binary = Path("Contents", "MacOS", name)
        if len(running.parents) >= 3 and running.parents[2].name in names:
            root = running.parents[2]
            if root / binary == running:
                return root, root.name, binary
        raise ValueError("Unrecognized macOS installation layout")
    windows = target_platform == "windows-x64"
    exe = name + (".exe" if windows else "")
    if product == "lab" and running.name == exe:
        root = running.parent
        if (root / "_internal").is_dir() and root.parent != root:
            return root, name, Path(exe)
    if product in {"power", "birds"} and running.name == exe:
        return running, exe, Path()
    if product == "voz" and windows and running.name == exe:
        return running, exe, Path()
    bundle = name + ".vst3"
    binary = Path("Contents", "x86_64-win" if windows else "x86_64-linux", bundle if windows else name + ".so")
    if len(running.parents) >= 3 and running.parents[2].name == bundle:
        root = running.parents[2]
        if root / binary == running:
            return root, bundle, binary
    raise ValueError("Unrecognized installation layout")


def report(path, state, version=""):
    temporary = path.with_suffix(".tmp")
    temporary.write_text(f"{state}\n{version}\n", encoding="ascii")
    os.replace(temporary, path)


def temp_profile_enabled(path):
    return path.is_file() and path.read_bytes() == b"1"


def wait_for_exit(pid, consent):
    if os.name == "nt":
        import ctypes
        from ctypes import wintypes
        from ctypes import WinDLL

        kernel = WinDLL("kernel32", use_last_error=True)
        kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        kernel.OpenProcess.restype = wintypes.HANDLE
        kernel.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
        kernel.WaitForSingleObject.restype = wintypes.DWORD
        kernel.CloseHandle.argtypes = [wintypes.HANDLE]
        handle = kernel.OpenProcess(0x00100000, False, pid)
        if not handle:
            if ctypes.get_last_error() == 87:
                return temp_profile_enabled(consent)
            raise OSError("Cannot wait for the application to close")
        try:
            for _ in range(21600):
                if not temp_profile_enabled(consent):
                    return False
                result = kernel.WaitForSingleObject(handle, 5000)
                if result == 0:
                    return True
                if result != 258:
                    raise OSError("Cannot wait for the application to close")
        finally:
            kernel.CloseHandle(handle)
    else:
        for _ in range(21600):
            if not temp_profile_enabled(consent):
                return False
            try:
                os.kill(pid, 0)
            except ProcessLookupError:
                return True
            time.sleep(5)
    return False


@contextmanager
def install_lock(target):
    # Kernel locks are released after a crash. Keep the same lock inode between runs.
    with target.with_name("." + target.name + ".dengue-update.lock").open("a+b") as lock:
        if os.name == "nt":
            import msvcrt
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def file_identity(path):
    info = path.stat()
    return info.st_dev, info.st_ino, info.st_mtime_ns


def replace_installation(target, replacement, identity, backup):
    if file_identity(target) != identity or backup.exists():
        raise OSError("Installation changed while the update was prepared")
    target.rename(backup)
    try:
        replacement.rename(target)
    except OSError:
        backup.rename(target)
        raise


def validate_runtime(target, replacement, runtime, target_platform, version):
    binary = replacement / runtime
    with binary.open("rb") as image:
        if target_platform in MAC_ARCHITECTURES:
            magic = MACH_HEADERS[MAC_ARCHITECTURES[target_platform]]
        else:
            magic = b"MZ" if target_platform == "windows-x64" else b"\x7fELF"
        if image.read(len(magic)) != magic:
            raise ValueError("Incorrect platform runtime")
    if target_platform in MAC_ARCHITECTURES:
        with (target / "Contents/Info.plist").open("rb") as existing:
            bundle_id = plistlib.load(existing)["CFBundleIdentifier"]
        with (replacement / "Contents/Info.plist").open("rb") as update:
            info = plistlib.load(update)
        if info.get("CFBundleIdentifier") != bundle_id or info.get("CFBundleShortVersionString") != version:
            raise ValueError("The signed bundle does not match this product and version")
        result = subprocess.run(
            ["/usr/bin/codesign", "--verify", "--deep", "--strict", str(replacement)],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=30,
        )
        if result.returncode:
            raise ValueError("macOS rejected the bundle's code signature")


def apply_update(product, target_platform, running, pid, consent, result, release):
    version, filename, size, checksum = release
    target, payload, runtime = installation(product, target_platform, running)
    # A portable Lab directory may contain user files. Require the original package
    # layout before replacing it, and keep the entire previous version as a backup.
    macos = target_platform in MAC_ARCHITECTURES
    if product == "lab" and not macos and any(i.name not in {"_internal", running.name} for i in target.iterdir()):
        raise ValueError("This installation contains additional files")
    backup = target.with_name("." + target.name.replace(".vst3", "") + ".dengue-previous-" + version)
    with install_lock(target), tempfile.TemporaryDirectory(prefix=".dengue-update-", dir=target.parent) as work:
        stage = Path(work)
        identity = file_identity(target)
        archive = stage / filename
        fetch_archive(filename, size, checksum, archive)
        prefix = ()
        if product == "birds":
            root = archive.stem if macos else ("Windows-x64" if target_platform == "windows-x64" else "Linux-x86_64")
            prefix = (root,)
            if target == running:
                bank_name = "Dengue Birds.bank"
                packaged_bank = extract_component(archive, bank_name, stage, prefix)
                with packaged_bank.open("rb") as new_bank, target.with_name(bank_name).open("rb") as installed_bank:
                    if hashlib.file_digest(new_bank, "sha256").digest() != hashlib.file_digest(installed_bank, "sha256").digest():
                        raise ValueError("Use the official archive to replace the standalone bank and application together")
        if macos:
            replacement = extract_component(archive, payload, stage, prefix, macos=True)
        else:
            replacement = extract_component(archive, payload, stage, prefix)
        validate_runtime(target, replacement, runtime, target_platform, version)
        if not temp_profile_enabled(consent):
            report(result, "available", version)
            return
        report(result, "ready", version)
        if wait_for_exit(pid, consent) and temp_profile_enabled(consent):
            replace_installation(target, replacement, identity, backup)
            report(result, "installed", version)
        else:
            report(result, "available", version)


def run(args):
    current = version_tuple(args.version)
    release = fetch_release(args.product, args.platform)
    version = release[0]
    if version_tuple(version) <= current:
        report(args.result, "current")
        return
    report(args.result, "available", version)
    if temp_profile_enabled(args.consent):
        try:
            apply_update(args.product, args.platform, args.running, args.pid, args.consent, args.result, release)
        except (OSError, ValueError, KeyError, plistlib.InvalidFileException, subprocess.TimeoutExpired, tarfile.TarError, zipfile.BadZipFile):
            report(args.result, "manual", version)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("product", choices=PRODUCTS)
    parser.add_argument("platform", choices=["windows-x64", "linux-x64", *MAC_ARCHITECTURES])
    parser.add_argument("version")
    parser.add_argument("running", type=Path)
    parser.add_argument("pid", type=int)
    parser.add_argument("consent", type=Path)
    parser.add_argument("result", type=Path)
    args = parser.parse_args()
    architectures = {MAC_ARCHITECTURES[args.platform]} if args.platform in MAC_ARCHITECTURES else {"amd64", "x86_64"}
    if args.pid <= 0 or platform.machine().lower() not in architectures:
        parser.error("Unsupported platform or process")
    try:
        run(args)
    except (OSError, ValueError):
        report(args.result, "offline")


if __name__ == "__main__":
    main()
