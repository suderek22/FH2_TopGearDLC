"""Build the current player probe patch against the unchanged 0.7.5 release."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

from build_power_lap_race_assets import build_rewards_scene

HERE = Path(__file__).parent
PROJECT = HERE.parent
VERSION = "0.7.5-probe4"
PREFIX = "TrackLoader_TopGear_0.7.5_platform-2.9.1/fh2-mods/CustomTracks/TopGear/"
LOGICAL = r"Cinematics\Global\RouteSpecific\5075\PostRace_Rewards_Championship_01.xml"


def build(release_path, archive_path, dll_path, output):
    dll = dll_path.read_bytes()
    if VERSION.encode() not in dll:
        raise ValueError(f"Build the {VERSION} DLL with build-probe.bat first")
    scene = build_rewards_scene(archive_path, "PostRace_Rewards_Championship_01.xml")
    digest = hashlib.sha256(scene).hexdigest()
    relative = "mediaoverride/" + LOGICAL.replace("\\", "/")
    with zipfile.ZipFile(release_path) as release:
        catalog = release.read(PREFIX + "media/media.catalog")
        manifest = release.read(PREFIX + "track.ini").decode("utf-8-sig")
        report = json.loads(release.read(PREFIX + "media/media.json"))
    old_hash = hashlib.sha256(catalog).hexdigest()
    if old_hash.lower() != report["catalog_sha256"].lower():
        raise ValueError("Release catalog/report hash mismatch")
    if LOGICAL.encode() in catalog or not catalog.endswith(b"\n"):
        raise ValueError("Unexpected baseline catalog")
    catalog += f"{digest}\t{len(scene)}\t{LOGICAL}\n".encode()
    catalog_hash = hashlib.sha256(catalog).hexdigest()
    def replace_hash(match):
        if match[2].lower() != old_hash:
            raise ValueError("Release manifest/catalog hash mismatch")
        return match[1] + catalog_hash
    manifest, changed = re.subn(r"(?m)^(CatalogSha256\s*=\s*)([0-9a-fA-F]{64})",
                               replace_hash, manifest)
    if changed != 1:
        raise ValueError("Expected exactly one media catalog hash in track.ini")
    native_relative = str(Path(*relative.split("/")))
    report["files"].append({
        "path": native_relative, "sha256": digest, "bytes": len(scene),
        "media_path": LOGICAL, "game_media_path": "game:\\media\\" + LOGICAL,
        "override_relative_path": native_relative,
    })
    report["catalog_sha256"] = catalog_hash
    pack = "fh2-mods/CustomTracks/TopGear/"
    payloads = {
        "fh2-mods/TrackLoader.dll": dll,
        pack + "track.ini": manifest.encode(),
        pack + "media/media.catalog": catalog,
        pack + "media/media.json": (json.dumps(report, indent=2) + "\n").encode(),
        pack + "media/" + relative: scene,
    }
    for name, data in payloads.items():
        path = output.joinpath(*name.split("/"))
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    zip_path = output.parent / (output.name + ".zip")
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as patch:
        for name, data in payloads.items():
            patch.writestr(name, data)
        patch.write(HERE / "probe_README.txt", "README.txt")
    zip_hash = hashlib.sha256(zip_path.read_bytes()).hexdigest()
    Path(str(zip_path) + ".sha256").write_text(
        f"{zip_hash}  {zip_path.name}\n", encoding="ascii")
    print(f"DLL SHA256 {hashlib.sha256(dll).hexdigest()}")
    print(f"Scene SHA256 {digest}")
    print(f"Catalog SHA256 {catalog_hash}")
    print(f"ZIP SHA256 {zip_hash}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=Path, required=True)
    parser.add_argument("--cinematics-archive", type=Path, required=True)
    parser.add_argument("--dll", type=Path, default=PROJECT / "bin/TrackLoader-probe.dll")
    parser.add_argument("--output", type=Path, default=PROJECT / f"TrackLoader-{VERSION}")
    args = parser.parse_args()
    build(args.release, args.cinematics_archive, args.dll, args.output)
