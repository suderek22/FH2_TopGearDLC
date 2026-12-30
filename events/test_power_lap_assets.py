import configparser
import hashlib
import json
import math
from pathlib import Path
import unittest
import xml.etree.ElementTree as ET
import zipfile

from build_power_lap_race_assets import build_intro_scene
from build_power_lap_route import DIRECTION, SPAWN
from build_visit import validate_exit_targets
from stage_power_lap import add_solo_race_flow, render_visit_catalog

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
    def test_visit_catalog_uses_native_entity_path_separators(self):
        catalog = render_visit_catalog({"files": [{
            "sha256": "0" * 64,
            "bytes": 1081,
            "media_path": "EntityModel/entities_trackloadercps_solo_power_lap.xml",
        }]})
        self.assertIn(
            b"1081\tEntityModel\\entities_trackloadercps_solo_power_lap.xml\n",
            catalog)

    def test_solo_activation_flow_is_event_scoped_and_restores_after_return(self):
        flow = ET.Element("stateflow")
        race_group = ET.fromstring("""
            <entity_group id="trackloadercps_power_lap">
              <entity id="power_lap_race">
                <component id="race_activation_flow">
                  <property id="TargetFlow" value="race_trigger_activation.root" />
                </component>
                <component id="career_race_options">
                  <property id="EventRaceId" value="90750" />
                </component>
              </entity>
            </entity_group>
        """)

        solo_group = add_solo_race_flow(flow, race_group)
        states = {state.get("id"): state for state in flow.findall("state")}
        solo_race = solo_group.find("entity[@id='solo_power_lap_race']")
        self.assertEqual(
            solo_race.find("component[@id='career_race_options']/property[@id='EventRaceId']").get("value"),
            "90751")
        self.assertEqual(
            solo_race.find("component[@id='race_activation_flow']/property[@id='TargetFlow']").get("value"),
            "trackloadercps.solo_power_lap_root")
        self.assertEqual(
            solo_race.find("component[@id='restore_forced_car']/property[@id='TargetFlow']").get("value"),
            "trackloadercps.solo_power_lap_restore_car")
        self.assertEqual(
            race_group.find("entity[@id='power_lap_race']/component[@id='career_race_options']/property[@id='EventRaceId']").get("value"),
            "90750")
        self.assertEqual(
            race_group.find("entity[@id='power_lap_race']/component[@id='race_activation_flow']/property[@id='TargetFlow']").get("value"),
            "race_trigger_activation.root")
        self.assertEqual(
            states["solo_power_lap_root"].find("behavior[@id='GameControlWrapper']/transition").get("id"),
            "onFailedToTakeControl")
        self.assertEqual(states["solo_power_lap_root"].find("node").get("state"),
                         "solo_power_lap_activation")

        activation = states["solo_power_lap_activation"]
        self.assertEqual([(node.get("id"), node.get("state")) for node in activation.findall("node")], [
            (None, "race_trigger_activation.load_cutscenes"), (None, "global.stop_car_gradual"),
            (None, "in_game_ui.enter_keep_ai"), (None, "race_trigger_activation.set_radio_mode_race_activation"),
            ("race_entry", "race_trigger_activation.offline_race_entry_flow"),
            ("prepare_race", "solo_power_lap_prepare"), ("set_ready_flag", "global.set_ready"),
            ("_enable_mixer_snapshot", "global.enable_mixer_snapshot"),
            ("_switch_render_mode_race", "global.switch_render_mode_race"),
            ("announce_ready", "global.broadcast_event"),
            ("prepare_for_freeroam", "race_trigger_activation.prepare_for_free_roam"),
            ("set_radio_mode_free_roam", "global.set_radio_mode_free_roam"),
            ("_switch_render_mode_free_roam", "global.switch_render_mode_race")])
        self.assertEqual({exit.get("id"): exit.get("target")
                          for exit in activation.findall("node[@id='race_entry']/exit")}, {
            "enter_race": "prepare_race", "exit_flow": "prepare_for_freeroam",
            "enter_road_trip": "prepare_for_freeroam", "enter_showcase": "prepare_for_freeroam"})
        self.assertEqual(activation.find("node[@id='announce_ready']").get("event"),
                         "TrackLoaderCpsSoloPowerLapRaceReady")
        self.assertEqual(activation.find("node[@id='announce_ready']/exit").get("target"), ".exit")
        self.assertEqual(activation.find("node[@id='_switch_render_mode_free_roam']/exit").get("target"), ".exit")
        prepare_states = [node.get("state") for node in states["solo_power_lap_prepare"].findall("node")]
        self.assertEqual(prepare_states, [
            "race_trigger_activation.prepare_offline_race_activation", "global.unload_player_car",
            "global.load_player_car", "global.restore_car_position", "global.wait_for_loading_complete",
            "global.load_entity_group"])
        self.assertEqual(
            states["solo_power_lap_prepare"].find("node[@state='global.load_player_car']").get("set_focus_car"),
            "true")
        self.assertFalse(states["solo_power_lap_prepare"].findall("node/exit"))
        self.assertEqual(set(states), {
            "solo_power_lap_root", "solo_power_lap_activation", "solo_power_lap_prepare",
            "solo_power_lap_restore_car"})
        validate_exit_targets(flow)
        restore_states = [node.get("state") for node in states["solo_power_lap_restore_car"].findall("node")]
        self.assertEqual(restore_states, [
            "global.wait_for_event", "global.wait_for_event", "global.wait_for_event", "global.unload_player_car",
            "global.select_in_current_garage_car", "global.load_player_car", "global.restore_car_position",
            "global.wait_for_loading_complete"])
        self.assertEqual(
            states["solo_power_lap_restore_car"].find("node[@state='global.select_in_current_garage_car']").get("clear_forced_pi"),
            "true")
        self.assertEqual(states["solo_power_lap_restore_car"].findall("node")[0].get("event"),
                         "TrackLoaderCpsSoloPowerLapRaceReady")
        self.assertEqual(states["solo_power_lap_restore_car"].findall("node")[1].get("event"), "RaceQuit")
        self.assertEqual(states["solo_power_lap_restore_car"].findall("node")[2].get("event"), "StartDriving")

    def test_exit_targets_must_name_sibling_nodes_or_declared_exits(self):
        valid = ET.fromstring("""
            <stategroup id="trackloadercps">
              <state id="outer">
                <exit id="done" />
                <node id="first" state="global.is_in_rivals_event">
                  <exit id="yes" target="second" />
                  <exit id="no" target=".done" />
                </node>
                <node id="second" state="inner">
                  <exit target="first.entry" />
                </node>
                <node state="global.set_ready"><exit target=".exit" /></node>
              </state>
              <state id="inner" />
            </stategroup>
        """)
        validate_exit_targets(valid)
        for target in ("inner", ".undeclared", "missing.entry", "second."):
            group = ET.fromstring(ET.tostring(valid))
            group.find("state/node[@id='first']/exit[@id='yes']").set("target", target)
            with self.subTest(target=target), self.assertRaises(ValueError):
                validate_exit_targets(group)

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

    def test_bucket_list_activation_and_postrace_use_shared_static_group(self):
        relative = "EntityModel/entities_trackloadercps_static_route.xml"
        static = ET.parse(STAGE / "visit/mediaoverride" / relative).getroot()
        postrace = ET.parse(
            STAGE / "media/mediaoverride/EntityModel/entities_trackloadercps_postrace.xml"
        ).getroot()
        startup = postrace.find("entity[@id='free_roam_start']")
        self.assertIsNotNone(startup)
        postrace.remove(startup)
        self.assertEqual(canonical(static), canonical(postrace))
        self.assertIsNone(static.find("entity[@id='top_gear_power_lap_map_marker']"))
        self.assertEqual(len(static.findall("entity[@id='top_gear_power_lap_sign']")), 1)
        self.assertIsNone(static.find("entity[@id='top_gear_solo_power_lap_sign']"))
        for profile in ("MapProfileHud.xml", "MapProfilePauseMenu.xml", "MapProfileTest.xml"):
            profile_root = ET.parse(STAGE.parent / "TrackLoaderMapProfiles" / profile).getroot()
            icon_group = profile_root.find(".//Group[@name='dunsfold_power_lap']")
            self.assertIsNotNone(icon_group)
            self.assertIsNotNone(
                icon_group.find("Filter[@tag='type'][@value='dunsfold_power_lap']"))
        flow = ET.parse(STAGE / "visit/mediaoverride/stateflow/trackloadercps.xml").getroot()
        self.assertEqual(len(flow.findall('state[@id="power_lap_signup"]')), 1)
        enter = flow.find('state[@id="enter"]')
        self.assertEqual(
            sum(node.get("state") == "free_roam_start.load_placeholder_trigger_zone"
                for node in enter.findall("node")),
            1)
        self.assertIsNotNone(flow.find('state[@id="solo_power_lap_signup"]'))
        self.assertEqual(
            [node.get("state") for node in
             flow.find('state[@id="solo_power_lap_signup"]').findall("node")],
            ["bucket_list_activation.hide_prompt", "global.ai_spawning_disable_and_wait",
             "global.load_entity_group"])
        self.assertIsNotNone(flow.find('state[@id="solo_power_lap_root"]'))
        self.assertIsNotNone(flow.find('state[@id="solo_power_lap_activation"]'))
        self.assertIsNotNone(flow.find('state[@id="solo_power_lap_restore_car"]'))
        restore_nodes = [node.get("state") for node in
                         flow.find('state[@id="solo_power_lap_restore_car"]').findall("node")]
        self.assertEqual(restore_nodes, [
            "global.wait_for_event", "global.wait_for_event", "global.wait_for_event",
            "global.unload_player_car",
            "global.select_in_current_garage_car", "global.load_player_car",
            "global.restore_car_position",
            "global.wait_for_loading_complete"])
        solo_race = ET.parse(
            STAGE / "visit/mediaoverride/EntityModel/entities_trackloadercps_solo_power_lap.xml"
        ).getroot().find("entity[@id='solo_power_lap_race']")
        self.assertEqual(
            solo_race.find("component[@id='race_activation_flow']/property[@id='TargetFlow']").get("value"),
            "trackloadercps.solo_power_lap_root")
        self.assertEqual(
            solo_race.find("component[@id='restore_forced_car']/property[@id='TargetFlow']").get("value"),
            "trackloadercps.solo_power_lap_restore_car")
        route_dir = STAGE / "media/mediaoverride/tracks/TopGearCPS/trackroutes"
        self.assertEqual((route_dir / "Route5076.nt").read_bytes(),
                         (route_dir / "Route5075.nt").read_bytes())

    def test_generated_catalogs_match_payloads(self):
        manifest = configparser.ConfigParser()
        manifest.read(STAGE / "track.ini")
        self.assertEqual(manifest["Track"]["Version"], "0.7.8-dev")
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
