"""Build a Dunsfold test variant with track 310 reachable only through Autoshow."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import sqlite3
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from build_native_room import PROJECT
from build_media import verify_native_bin_zip, write_native_bin_zip
from build_prop_test import _link_or_copy, atomic_write
from prepare_studio import REGISTRATION

ORIGINAL_CALL = b'<node state="global.load_homespace" />'
STUDIO_CALL = b'<node state="load_topgear_studio" />'
STUDIO_STATE = (b'  <state id="load_topgear_studio">\r\n'
                b'    <behavior id="LoadHomespace" track_id="310" />\r\n'
                b'  </state>\r\n')


def autoshow_patch(mount):
    override = mount / "mediaoverride/stateflow/autoshow.xml"
    if override.is_file():
        xml = override.read_bytes()
    else:
        with zipfile.ZipFile(mount / "media/stateflow.zip") as archive:
            xml = archive.read("autoshow.xml")
    root = ET.fromstring(xml)
    setup = root.find("./state[@id='pause_setup']")
    if (root.get("id") != "autoshow" or setup is None
            or setup.find("node[@state='global.load_homespace']") is None
            or xml.count(ORIGINAL_CALL) != 1 or root.find("./state[@id='load_topgear_studio']") is not None):
        raise ValueError("Unexpected native Autoshow pause setup")
    patched = xml.replace(ORIGINAL_CALL, STUDIO_CALL).replace(b"</stategroup>", STUDIO_STATE + b"</stategroup>")
    result = ET.fromstring(patched)
    if (result.find("./state[@id='pause_setup']/node[@state='load_topgear_studio']") is None
            or result.find("./state[@id='load_topgear_studio']/behavior").get("track_id") != "310"):
        raise ValueError("Studio diagnostic Autoshow state did not validate")
    return patched


def write_stateflow_archive(source, replacements, target):
    with tempfile.TemporaryDirectory(prefix="topgear-autoshow-") as temp:
        extracted = Path(temp)
        expected = []
        with zipfile.ZipFile(source) as native:
            for member in native.infolist():
                path = extracted / member.filename
                if member.is_dir() or not path.resolve().is_relative_to(extracted.resolve()):
                    raise ValueError(f"Unexpected native stateflow member: {member.filename}")
                data = replacements.get(member.filename, native.read(member))
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
                expected.append((member.filename, hashlib.sha256(data).hexdigest()))
        target.parent.mkdir(parents=True, exist_ok=True)
        write_native_bin_zip(extracted, [name for name, _ in expected], target)
        verify_native_bin_zip(target, expected)
    with zipfile.ZipFile(source) as native, zipfile.ZipFile(target) as candidate:
        changed = {name for name in native.namelist() if native.read(name) != candidate.read(name)}
        if changed != set(replacements):
            raise ValueError(f"Unexpected patched stateflow members: {changed}")



def common_homespace_archive(source, target):
    with zipfile.ZipFile(source) as stock:
        shared = stock.read("global.xml")
        garage = stock.read("garage.xml")
    stock_load = b'<behavior id="LoadHomespace" track_id="308" />'
    if shared.count(stock_load) != 1 or garage.count(ORIGINAL_CALL) != 1:
        raise ValueError("Native shared homespace and garage states did not match")
    replacement = (b'  <state id="load_stock_homespace">\r\n'
                   b'    ' + stock_load + b'\r\n'
                   b'  </state>\r\n')
    shared = shared.replace(stock_load, stock_load.replace(b'308', b'310'))
    shared = shared.replace(b"</stategroup>", replacement + b"</stategroup>")
    garage = garage.replace(ORIGINAL_CALL, b'<node state="global.load_stock_homespace" />')
    for data in (shared, garage):
        ET.fromstring(data)
    write_stateflow_archive(source, {"global.xml": shared, "garage.xml": garage}, target)


def registration(mount, topgear):
    sql = (topgear / "registration.sql").read_bytes().rstrip() + b"\n\n" + REGISTRATION.encode("ascii")
    databases = [mount / p for p in ("media/stripped/gamedbRC.slt", "mediaoverride/Stripped/gamedbRC.slt")]
    checked = []
    for database in databases:
        if not database.is_file():
            continue
        with sqlite3.connect(database.resolve().as_uri() + "?mode=ro", uri=True) as source:
            with sqlite3.connect(":memory:") as candidate:
                source.backup(candidate)
                candidate.executescript("BEGIN;\n" + sql.decode("utf-8-sig") + "\nCOMMIT;")
                tracks = candidate.execute(
                    "SELECT id, IsHomespace, ContentId, Active FROM Tracks WHERE id IN (308,310,10000) ORDER BY id"
                ).fetchall()
                if tracks != [(308, 1, 0, 0), (310, 1, 0, 0), (10000, 0, 0, 1)]:
                    raise ValueError(f"Unexpected Autoshow test registrations: {tracks}")
                checked.append(database)
    if not checked:
        raise ValueError("No FH2 registration database found")
    return sql


def build(mount, topgear, scene, output):
    patched = autoshow_patch(mount)
    sql = registration(mount, topgear)
    config = (topgear / "track.ini").read_text(encoding="utf-8-sig")
    if re.search(r"(?m)^Id\s*=\s*10000\s*$", config) is None:
        raise ValueError("Expected the Dunsfold browser manifest")
    config, count = re.subn(r"(?m)^RegistrationSha256\s*=\s*[0-9a-f]{64}$",
                            "RegistrationSha256 = " + hashlib.sha256(sql).hexdigest(), config)
    if count != 1:
        raise ValueError("Expected one TrackLoader registration hash")
    config = re.sub(r"(?m)^SaveDuringVisit\s*=\s*1$", "SaveDuringVisit = 0", config)
    config = config.replace("[Experimental]\n", "[Experimental]\nStudioAutoshow = 1\n", 1)
    (output / "fh2-mods/CustomTracks").mkdir(parents=True)
    track = output / "fh2-mods/CustomTracks/TopGear"
    shutil.copytree(topgear, track, copy_function=_link_or_copy)
    atomic_write(track / "registration.sql", sql)
    atomic_write(track / "track.ini", config.encode("utf-8"))
    shutil.copy2(PROJECT.parent / "bin/TrackLoader.dll", output / "fh2-mods/TrackLoader.dll")
    media = output / "Mount/mediaoverride"
    shutil.copytree(scene, media / "tracks/HomeSpace04", ignore=shutil.ignore_patterns("bin"))
    (media / "stateflow").mkdir()
    (media / "stateflow/autoshow.xml").write_bytes(patched)
    write_stateflow_archive(mount / "media/stateflow.zip", {"autoshow.xml": patched},
                            output / "Mount/media/stateflow.zip")
    manifests = list((output / "fh2-mods/CustomTracks").rglob("track.ini"))
    if manifests != [track / "track.ini"]:
        raise ValueError("Only Dunsfold should be discoverable in TrackBrowser")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("mount", "topgear", "scene", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    build(args.mount, args.topgear, args.scene, args.output)
