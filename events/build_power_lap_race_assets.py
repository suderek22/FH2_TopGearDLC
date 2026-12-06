"""Build route-specific Power Lap race-line and rewards assets."""
import argparse
import math
from pathlib import Path
import re
import struct
import xml.etree.ElementTree as ET
import zipfile

from build_power_lap_route import PROJECT, SPAWN, DIRECTION, fm5_route_positions, geometry


def build_race_line():
    with zipfile.ZipFile(PROJECT / "source/topgear/ribbon_00/AI.zip") as archive:
        source = geometry(archive.read("Track.geo"))
    positions = fm5_route_positions(source["positions"])
    fields = source["fields"]
    sides = zip(*(fields[f"fNormal{axis}"]["values"] for axis in "XZY"))
    chi = fields["fChiOptimal"]["values"]
    assert math.dist(positions[0], positions[-1]) <= 3
    assert all(1.0 <= math.dist(a, b) <= 3 for a, b in zip(positions, positions[1:]))
    payload = bytearray(struct.pack("<QQIIiI", 0, 0, 1, len(positions), -1, 0))
    payload.extend(struct.pack("<4q3I4x", 0, 0, -1, -1, len(positions), 1, 1))
    for pos, side, line in zip(positions, sides, chi, strict=True):
        assert all(math.isfinite(v) for v in (*pos, *side, line))
        optimal = round(max(-1, min(1, line)) * 32767)
        payload.extend(struct.pack("<8f8h", *pos, 0, *side, 0,
                                   -16384, 16384, optimal, 0, 0, 0, 32767, -32767))
    assert len(payload) == 80 + 48 * len(positions)
    header = struct.pack("<4sIII", b"FTWO", 3, 0, len(payload))
    return header + payload + header


def build_intro_scene(archive_path):
    with zipfile.ZipFile(archive_path) as archive:
        root = ET.fromstring(archive.read("Global/PreRace_Intro_Complete.xml"))
    scene = root.find("Scene")
    assert scene.get("SpecificRouteID") == "10000"
    scene.set("SpecificRouteID", "")
    group = scene.find("Group")
    # Work in the route-start locator's axes so the shot stays on Dunsfold.
    fx, fz = DIRECTION
    lateral = -1.65
    origin = (SPAWN[0] - 3.5 * fx + lateral * fz, SPAWN[1],
              SPAWN[2] - 3.5 * fz - lateral * fx)
    def local(point):
        x, y, z = (point[i] - origin[i] for i in range(3))
        return (x * fz - z * fx, y, x * fx + z * fz)

    camera_pos = local((-180, 12, 12))
    target_pos = local((SPAWN[0], 0, SPAWN[2]))
    delta = tuple(target_pos[i] - camera_pos[i] for i in range(3))
    distance = math.sqrt(sum(v * v for v in delta))
    panel_pos = tuple(camera_pos[i] + delta[i] * 4 / distance for i in range(3))
    transforms = {"IntroCam_01": camera_pos, "IntroCam_01_Target": target_pos,
                  "PreRace_UIPanel": panel_pos}
    for name, position in transforms.items():
        node = group.find(f"*[@name='{name}']")
        node.set("space", "route:start_location_000")
        for axis, value in zip("XYZ", position, strict=True):
            node.set("Pos" + axis, str(value))
        node.set("Roll", "0")
    camera = group.find("Camera[@name='IntroCam_01']")
    camera.set("FocalDistance", str(distance))
    camera.set("Aperture", "8")
    panel = group.find("UIPanel[@name='PreRace_UIPanel']")
    panel.set("Yaw", str(math.atan2(delta[0], delta[2])))
    panel.set("Pitch", str(math.atan2(-delta[1], math.hypot(delta[0], delta[2]))))
    timeline = root.find("Timeline")
    for track in list(timeline):
        if track.get("path", "").startswith(
                ("SceneRoot.IntroCam_01.", "SceneRoot.IntroCam_01_Target.")):
            timeline.remove(track)
    # Slow lateral slide, with the panel following the camera to preserve framing.
    for name in ("IntroCam_01", "PreRace_UIPanel"):
        track = ET.SubElement(timeline, "Track", path=f"SceneRoot.{name}.PosX")
        x = transforms[name][0]
        for time, value in ((0.5, x), (5.5, x + 1.5)):
            ET.SubElement(track, "Key", time=str(time), value=str(value))
    ET.indent(root, space="  ")
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)


def build_rewards_scene(archive_path, filename="PostRace_Rewards_Complete_01.xml"):
    expected_models = {
        "PostRace_Rewards_Complete_01.xml": 26,
        "PostRace_Rewards_Championship_01.xml": 30,
    }[filename]
    with zipfile.ZipFile(archive_path) as archive:
        name = next(name for name in archive.namelist()
                    if name.replace(chr(92), "/").lower() == "global/" + filename.lower())
        source = archive.read(name).decode("utf-8-sig")
    models = re.findall(r"^\s*<AnimatedModel\b[^\r\n]*/>", source, re.M)
    names = {ET.fromstring(model.strip()).get("name") for model in models}
    assert len(models) == len(names) == expected_models and source.count('SpecificRouteID="10065"') == 1
    scene = source.replace('SpecificRouteID="10065"', 'SpecificRouteID=""')
    for model in models:
        scene = scene.replace(model, "")
    track = re.compile(r'<Track\b[^>]*\bpath="SceneRoot\.([^".]+)\.[^"]*"[^>]*(?:/>|>.*?</Track>)', re.S)
    scene, removed = track.subn(lambda m: "" if m[1] in names else m[0], scene)
    assert removed == 2 * expected_models + sum(1 for m in track.finditer(scene))
    assert not any(f"SceneRoot.{name}." in scene for name in names)
    ET.fromstring(scene)
    return scene.encode("utf-8-sig")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cinematics-archive", type=Path, required=True)
    parser.add_argument("--output", type=Path,
                        default=Path(__file__).parent / "power-lap/staged-rc5/mediaoverride")
    args = parser.parse_args()
    package = args.output
    archive = args.cinematics_archive
    for relative, content in (
        ("OpenWorld/TopGearCPS/AITracks/Route5075.owt", build_race_line()),
        ("Cinematics/Global/RouteSpecific/5075/PostRace_Rewards_Complete_01.xml",
         build_rewards_scene(archive)),
        ("Cinematics/Global/RouteSpecific/5075/PostRace_Rewards_Championship_01.xml",
         build_rewards_scene(archive, "PostRace_Rewards_Championship_01.xml")),
        ("Cinematics/Global/RouteSpecific/5075/PreRace_Intro_Complete.xml",
         build_intro_scene(archive)),
    ):
        path = package / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)
        print(path, len(content))
