import hashlib
import json
import math
from pathlib import Path
import unittest
import xml.etree.ElementTree as ET
import zipfile

from build_power_lap_race_assets import build_intro_scene
from build_power_lap_route import DIRECTION, SPAWN

HERE = Path(__file__).parent
FILES = HERE / "power-lap"
STAGE = FILES / "staged-0.7.5/TopGear"
ARCHIVE = Path(r"F:\fh2port-azimuth1.0\Anthem_1.0.0.64_x64__8wekyb3d8bbwe\Mount\media\Cinematics.zip")
GLOBAL_MEDIA_PATHS = {
    "Cinematics\\Global\\RouteSpecific\\5075\\PostRace_Rewards_Complete_01.xml",
    "Cinematics\\Global\\RouteSpecific\\5075\\PreRace_Intro_Complete.xml",
    "Cinematics\\Global\\RouteSpecific\\5076\\PostRace_Rewards_Championship_01.xml",
    "Cinematics\\Global\\RouteSpecific\\5076\\PostRace_Rewards_Complete_01.xml",
    "Cinematics\\Global\\RouteSpecific\\5076\\PreRace_Intro_Complete.xml",
    "EntityModel\\entities_trackloadercps_postrace.xml",
    "OpenWorld\\TopGearCPS\\AITracks\\Route5075.owt",
    "OpenWorld\\TopGearCPS\\AITracks\\Route5076.owt",
}


def locators(path):
    return {entry.find("Name").get("value"): entry.find("SceneTransform").attrib
            for entry in ET.parse(path).findall("Locator")}


def position(matrix):
    return tuple(float(matrix[f"value._4{i}"]) for i in (1, 2, 3))


def canonical(node):
    return ET.canonicalize(ET.tostring(node, encoding="unicode"), strip_text=True)


class PowerLapAssets(unittest.TestCase):
    def test_only_requested_gate_changes(self):
        baseline = locators(FILES / "staged-21-grid-map-restored/TopGear/media/mediaoverride/tracks/TopGearCPS/trackroutes/Route5075.nt")
        revised = locators(FILES / "Route5075.nt")
        centers = [name for name in revised
                   if name.startswith("route_checkpoint_") and name[-1].isdigit()]
        self.assertEqual(len(centers), 21)
        widened = {8: (35.2, 9.3), 9: (39.1, 5.4),
                   16: (32.5, 12.0), 17: (32.5, 12.3)}
        for n in range(21):
            name = f"route_checkpoint_{n:03}"
            old = f"route_checkpoint_{n if n < 14 else n + 1:03}"
            self.assertEqual(revised[name], baseline[old])
            left, right = widened.get(n, (7, 7))
            for suffix, distance in (("_left", left), ("_right", right)):
                self.assertAlmostEqual(math.dist(position(revised[name]),
                                               position(revised[name + suffix])), distance, delta=0.0001)
                if n not in widened:
                    self.assertEqual(revised[name + suffix], baseline[old + suffix])
        for name, matrix in baseline.items():
            if not name.startswith(("route_checkpoint_", "start_location_")):
                self.assertEqual(revised[name], matrix)
        self.assertEqual(sum(name.startswith("start_location_") for name in revised), 12)
        for slot in range(12):
            x, y, z = position(revised[f"start_location_{slot:03}"])
            behind = -((x - SPAWN[0]) * DIRECTION[0] + (z - SPAWN[2]) * DIRECTION[1])
            self.assertAlmostEqual(behind, 3.5 + (slot // 2) * 9, delta=0.001)
            self.assertEqual(y, round(SPAWN[1], 6))

    def test_intro_replaces_only_mainland_opening_shot(self):
        with zipfile.ZipFile(ARCHIVE) as archive:
            original = ET.fromstring(archive.read("Global/PreRace_Intro_Complete.xml"))
        revised = ET.fromstring(build_intro_scene(ARCHIVE))
        self.assertEqual(revised.find("Scene").get("SpecificRouteID"), "")
        changed = {"IntroCam_01", "IntroCam_01_Target", "PreRace_UIPanel"}
        old_nodes = {node.get("name"): node for node in original.findall("./Scene/Group/*")}
        for node in revised.findall("./Scene/Group/*"):
            if node.get("name") in changed:
                self.assertEqual(node.get("space"), "route:start_location_000")
            else:
                self.assertEqual(canonical(node), canonical(old_nodes[node.get("name")]))
        kept = {track.get("path"): canonical(track) for track in revised.findall("./Timeline/Track")}
        for track in original.findall("./Timeline/Track"):
            path = track.get("path")
            if path.startswith(("SceneRoot.IntroCam_01.", "SceneRoot.IntroCam_01_Target.")):
                if path == "SceneRoot.IntroCam_01.PosX":
                    self.assertNotEqual(kept[path], canonical(track))
                else:
                    self.assertNotIn(path, kept)
            else:
                self.assertEqual(kept[path], canonical(track))
        self.assertEqual(canonical(original.find("Loops")), canonical(revised.find("Loops")))
        group = revised.find("./Scene/Group")
        camera = group.find("Camera[@name='IntroCam_01']")
        fx, fz = DIRECTION
        x, y, z = (float(camera.get("Pos" + axis)) for axis in "XYZ")
        origin = position(locators(FILES / "Route5075.nt")["start_location_000"])
        world = (origin[0] + x * fz + z * fx, origin[1] + y,
                 origin[2] - x * fx + z * fz)
        self.assertLess(math.dist(world, (-180, 12, 12)), 0.02)
        for name in ("IntroCam_01", "PreRace_UIPanel"):
            keys = revised.find(f"./Timeline/Track[@path='SceneRoot.{name}.PosX']")
            self.assertAlmostEqual(float(keys[1].get("value")) - float(keys[0].get("value")), 1.5)

    def test_signup_and_postrace_have_one_shared_marker(self):
        relative = "EntityModel/entities_trackloadercps_static_route.xml"
        static = ET.parse(STAGE / "visit/mediaoverride" / relative).getroot()
        postrace = ET.parse(FILES / "runtime-test/mediaoverride/EntityModel/entities_trackloadercps_postrace.xml").getroot()
        startup = postrace.find("entity[@id='free_roam_start']")
        self.assertIsNotNone(startup)
        postrace.remove(startup)
        self.assertEqual(canonical(static), canonical(postrace))
        self.assertIsNone(static.find("entity[@id='top_gear_power_lap_map_marker']"))
        sign = static.find("entity[@id='top_gear_power_lap_sign']")
        values = {(p.get("component"), p.get("id")): p.get("value") for p in sign.findall("property")}
        self.assertEqual(values["map_element", "Enabled"], "true")
        self.assertEqual(values["map_element", "FilterType"], "dunsfold_power_lap")
        self.assertEqual(values["map_context", "TitleStringID"], "InGame.IDS_SignUp1")
        self.assertEqual(values["map_context", "DescriptionStringID"], "")
        self.assertTrue(values["prompt", "IconPath"].endswith("/campaign_event_circuit.png"))
        self.assertEqual(values["activation_state_machine", "TargetFlow"], "trackloadercps.power_lap_signup")
        self.assertEqual(values["prompt", "SpawnTriggerZone"], "true")
        solo = static.find("entity[@id='top_gear_solo_power_lap_sign']")
        self.assertIsNotNone(solo)
        solo_values = {(p.get("component"), p.get("id")): p.get("value")
                       for p in solo.findall("property")}
        self.assertEqual(solo_values["activation_trigger", "TriggerZoneName"], "race_trigger_zone_rt5076")
        self.assertEqual(solo_values["activation_state_machine", "TargetFlow"],
                         "trackloadercps.solo_power_lap_signup")
        self.assertEqual(solo_values["map_element", "FilterType"], "bucket_list_slot")
        self.assertEqual(solo_values["map_element", "Position"], "283.04,0.23,220.75")
        flow = ET.parse(STAGE / "visit/mediaoverride/stateflow/trackloadercps.xml").getroot()
        self.assertIsNotNone(flow.find('state[@id="solo_power_lap_signup"]'))
        route_dir = STAGE / "media/mediaoverride/tracks/TopGearCPS/trackroutes"
        self.assertEqual((route_dir / "Route5076.nt").read_bytes(),
                         (route_dir / "Route5075.nt").read_bytes())

    def test_generated_catalogs_match_payloads(self):
        for folder, report_name in (("media", "media.json"), ("visit", "visit.json")):
            root = STAGE / folder
            report = json.loads((root / report_name).read_text())
            catalog = root / report.get("catalog_name", "media.catalog")
            self.assertEqual(hashlib.sha256(catalog.read_bytes()).hexdigest().upper(),
                             report["catalog_sha256"].upper())
            for row in report["files"]:
                path = root / row.get("path", str(Path("mediaoverride") / row["media_path"]))
                self.assertEqual(path.stat().st_size, row["bytes"], str(path))
                self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest().upper(),
                                 row["sha256"].upper(), str(path))
            if folder == "media":
                self.assertTrue(GLOBAL_MEDIA_PATHS.issubset(
                    {row["media_path"] for row in report["files"]}))


if __name__ == "__main__":
    unittest.main()
