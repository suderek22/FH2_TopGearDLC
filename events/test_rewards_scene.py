from pathlib import Path
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zipfile

from build_power_lap_race_assets import build_rewards_scene


def stock_scene(models):
    root = ET.Element("Cinematic")
    group = ET.SubElement(ET.SubElement(root, "Scene", SpecificRouteID="10065"), "Group")
    for i in range(models):
        ET.SubElement(group, "AnimatedModel", name=f"Driver{i}")
    ET.SubElement(group, "UIPanel", name="ChampionshipUIPanel001")
    ET.SubElement(group, "Camera", name="Camera")
    ET.SubElement(ET.SubElement(root, "Loops"), "Loop", name="ChampionStatus_LOOP_END")
    ET.SubElement(ET.SubElement(root, "Bookmarks"), "Bookmark", name="Rewards_START")
    timeline = ET.SubElement(root, "Timeline", duration="30")
    for i in range(models):
        for property_name in ("Position", "Animation"):
            track = ET.SubElement(timeline, "Track", path=f"SceneRoot.Driver{i}.{property_name}")
            ET.SubElement(track, "Key", time="0", value="0")
    track = ET.SubElement(timeline, "Track", path="SceneRoot.Camera.FOV")
    ET.SubElement(track, "Key", time="0", value="60")
    ET.indent(root)
    return ET.tostring(root, encoding="utf-8-sig").replace(b"\n", b"\r\n")


def canonical(node):
    return ET.canonicalize(ET.tostring(node, encoding="unicode"), strip_text=True)


class RewardsSceneTests(unittest.TestCase):
    def test_both_variants_preserve_ui_cameras_bookmarks_and_loops(self):
        for filename, count in (
            ("PostRace_Rewards_Complete_01.xml", 26),
            ("PostRace_Rewards_Championship_01.xml", 30),
        ):
            with self.subTest(filename=filename), tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "Cinematics.zip"
                source = stock_scene(count)
                with zipfile.ZipFile(path, "w") as archive:
                    archive.writestr("Global/" + filename, source)
                result = build_rewards_scene(path, filename)
                original, revised = ET.fromstring(source), ET.fromstring(result)
                self.assertTrue(result.startswith(b"\xef\xbb\xbf"))
                self.assertEqual(revised.find("Scene").get("SpecificRouteID"), "")
                self.assertEqual(revised.findall(".//AnimatedModel"), [])
                for tag in ("Loops", "Bookmarks"):
                    self.assertEqual(canonical(original.find(tag)), canonical(revised.find(tag)))
                expected = [canonical(node) for node in original.findall("./Scene/Group/*")
                            if node.tag != "AnimatedModel"]
                self.assertEqual(expected, [canonical(node) for node in revised.findall("./Scene/Group/*")])
                self.assertEqual(original.find("Timeline").attrib, revised.find("Timeline").attrib)
                self.assertEqual([canonical(original.find("./Timeline/Track[@path='SceneRoot.Camera.FOV']"))],
                                 [canonical(node) for node in revised.findall("./Timeline/Track")])

    def test_championship_rejects_an_incomplete_model_set(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "Cinematics.zip"
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("Global/PostRace_Rewards_Championship_01.xml", stock_scene(29))
            with self.assertRaises(AssertionError):
                build_rewards_scene(path, "PostRace_Rewards_Championship_01.xml")


if __name__ == "__main__":
    unittest.main()
