"""Install the packed Autoshow retry into the existing test runtime while it is stopped."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import zipfile

from build_native_room import PROJECT
from build_prop_test import atomic_write


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("--launch", action="store_true")
    options = parser.parse_args()
    check = subprocess.check_output(
        ["tasklist.exe", "/FI", "IMAGENAME eq azimuth.exe", "/FO", "CSV", "/NH"],
        text=True, errors="replace")
    if '"azimuth.exe"' in check.casefold():
        raise ValueError("Close Azimuth before installing the packed Autoshow retry")
    runtime = options.runtime.resolve()
    launcher = runtime / "azimuth.exe"
    title, = runtime.glob("Anthem_1.0.0.64_x64__8wekyb3d8bbwe")
    mount = title / "Mount"
    builds = PROJECT / "build"
    previous = builds / "topgear-autoshow-test"
    update = builds / "topgear-autoshow-test-packed"
    rels = ("fh2-mods/TrackLoader.dll", "fh2-mods/CustomTracks/TopGear/track.ini")
    files = [(runtime / rel, previous / rel, update / rel) for rel in rels]
    archive = mount / "media/stateflow.zip"
    packed = update / "Mount/media/stateflow.zip"
    with zipfile.ZipFile(archive) as native, zipfile.ZipFile(packed) as patched:
        changed = [key for key in native.namelist() if native.read(key) != patched.read(key)]
        if changed != ["autoshow.xml"] or b'global.load_homespace' not in native.read("autoshow.xml"):
            raise ValueError("Expected a stock-compatible live stateflow archive")
    for target, old, _ in files:
        if digest(target) != digest(old):
            raise ValueError(f"Installed file differs from the first test: {target}")
    backup = update / "runtime-backup"
    backup.mkdir()
    files.append((archive, archive, packed))
    for target, _, _ in files:
        shutil.copy2(target, backup / target.name)
    try:
        for target, _, candidate in files:
            atomic_write(target, candidate.read_bytes())
            if digest(target) != digest(candidate):
                raise ValueError(f"Could not verify installed file: {target}")
    except Exception:
        for target, _, _ in files:
            atomic_write(target, (backup / target.name).read_bytes())
        raise
    print(f"Packed retry installed. Original files copied to {backup}.")
    if options.launch:
        process = subprocess.Popen([str(launcher), f"--game={title}", "--skip-launcher"], cwd=runtime)
        print(f"Azimuth PID {process.pid}")


if __name__ == "__main__":
    main()
