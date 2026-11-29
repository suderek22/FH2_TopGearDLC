"""Stage an isolated Autoshow-to-studio diagnostic. Takes no live game paths as output."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sqlite3
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from build_studio_scene import verify_native_bin_zip, write_native_bin_zip
from prepare_studio import REGISTRATION, verify_registration

STOCK = b'<behavior id="LoadHomespace" track_id="308" />'
STUDIO = b'<behavior id="LoadHomespace" track_id="310" />'


def stage_stateflow(source, target):
    with tempfile.TemporaryDirectory(prefix="fh2-studio-flow-") as temp:
        extracted = Path(temp)
        expected = []
        with zipfile.ZipFile(source) as stock:
            for member in stock.infolist():
                name = member.filename
                path = extracted / name
                if not path.resolve().is_relative_to(extracted.resolve()) or member.is_dir():
                    raise ValueError(f"Unexpected stateflow archive entry: {name}")
                contents = stock.read(member)
                if name == "global.xml":
                    if contents.count(STOCK) != 1 or STUDIO in contents:
                        raise ValueError("Expected exactly one stock LoadHomespace behavior")
                    contents = contents.replace(STOCK, STUDIO)
                    root = ET.fromstring(contents)
                    behavior = root.find("./state[@id='load_homespace']/behavior[@id='LoadHomespace']")
                    if behavior is None or behavior.get("track_id") != "310":
                        raise ValueError("Unexpected native HomeSpace behavior path")
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(contents)
                expected.append((name, hashlib.sha256(contents).hexdigest()))
            if "global.xml" not in stock.namelist():
                raise ValueError("Missing stock global stateflow")
        write_native_bin_zip(extracted, [name for name, _ in expected], target)
        verify_native_bin_zip(target, expected)
    with zipfile.ZipFile(source) as stock, zipfile.ZipFile(target) as candidate:
        changes = [name for name in stock.namelist() if stock.read(name) != candidate.read(name)]
        if changes != ["global.xml"] or candidate.read("global.xml") != stock.read("global.xml").replace(STOCK, STUDIO):
            raise ValueError("Diagnostic alters more than the native homespace destination")


def stage_database(source, target):
    verify_registration(source)
    with sqlite3.connect(source.resolve().as_uri() + "?mode=ro", uri=True) as native:
        with sqlite3.connect(target) as candidate:
            native.backup(candidate)
            candidate.executescript("BEGIN;\n" + REGISTRATION + "COMMIT;")
            if candidate.execute("PRAGMA quick_check").fetchone() != ("ok",):
                raise ValueError("Diagnostic database failed SQLite validation")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("mount", "scene", "output"):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(args.mount.resolve()):
        raise ValueError("Stage the smoke test outside the live mount")
    args.output.mkdir(parents=True)
    media = args.output / "media"
    track = media / "tracks/HomeSpace04"
    shutil.copytree(args.scene, track, ignore=shutil.ignore_patterns("bin"))
    stage_stateflow(args.mount / "media/stateflow.zip", media / "stateflow.zip")
    database_paths = [Path("media/stripped/gamedbRC.slt"), Path("mediaoverride/Stripped/gamedbRC.slt")]
    used = []
    for relative in database_paths:
        source = args.mount / relative
        if source.is_file():
            dest = args.output / relative
            dest.parent.mkdir(parents=True, exist_ok=True)
            stage_database(source, dest)
            used.append(relative.as_posix())
    if not used:
        raise ValueError("Could not locate the native registration database")
    (args.output / "smoke-test.json").write_text(json.dumps({
        "entry": "Native showroom flow redirected to HomeSpace04 in this isolated test only",
        "track_id": 310, "original_track_id": 308, "database_files": used,
        "track_path": track.relative_to(args.output).as_posix(),
        "live_load_verified": False,
    }, indent=2) + "\n")


if __name__ == "__main__":
    main()
