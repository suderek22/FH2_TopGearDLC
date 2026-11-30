"""Stage the Dunsfold Studio outpost on the existing custom track visit."""
import argparse
from copy import deepcopy
import hashlib
import json
import math
from pathlib import Path
import shutil
import struct
import xml.etree.ElementTree as ET
import zipfile

from build_native_room import PROJECT
from build_media import media_catalog
from build_prop_test import _link_or_copy, atomic_write
from build_session import write_visit_catalog
from build_visit import xml_bytes
from collision import ground_hits, read_physics
from fh2_world import MiniZip

X, Z = 357, 233
ENTITY = "topgear_studio_outpost"
STATE = "studio_outpost"
TRIGGER = r"tracks\TopGearCPS\triggerzones\tz_race_activations\studio_outpost.tz"


def ground(media):
    archive = MiniZip(media / "GeoChunk0.minizip")
    hits = []
    for index, (key,) in enumerate(struct.iter_unpack("<I", (media / "ChunkMap0.dat").read_bytes())):
        if key >> 24 != 1:
            continue
        cell = read_physics(archive.read(index))
        x0, _, z0, _, x1, _, z1, _ = cell["bounds"]
        if not (x0 - 8 <= X <= x1 + 8 and z0 - 8 <= Z <= z1 + 8):
            continue
        triangles = [{"flags": (row[0] << 24) | (row[1] << 16), "vertices": row[2:5]}
                     for row in cell["triangles"]]
        cell_hits = ground_hits({"cells": [{"index": key & 0xFFFFFF, "vertices": cell["vertices"],
                                            "triangles": triangles}]}, X, Z)
        hits.extend(hit for hit in cell_hits if cell["triangles"][hit["triangle"]][6] > 0.5)
    if not hits:
        raise ValueError("Studio outpost has no upward-facing collision at the requested coordinates")
    return max(hits, key=lambda hit: hit["height"])


def add_outpost(root, group, height, stock_entities):
    position = f"{X},{height:.6f},{Z}"
    outpost = ET.SubElement(root, "entity", id=ENTITY, template="activation_location_base")
    with zipfile.ZipFile(stock_entities) as archive:
        templates = ET.fromstring(archive.read("Templates/templates_locations.xml"))
    native = templates.find("entity_template[@name='activation_location_festival']")
    for component in native.findall("component"):
        if component.get("id") != "feature_toggle":
            outpost.append(deepcopy(component))
    props = {
        "activation_trigger": {"TriggerZoneName": ENTITY + "_zone"},
        "activation_state_machine": {"TargetFlow": group + "." + STATE},
        "prompt": {"TriggerPos": position, "TriggerRadius": "12", "SpawnTriggerZone": "false",
                   "NameLine1Text": "InGame.IDS_GarageHeading", "ARNameLine1Text": "InGame.IDS_GarageHeading",
                   "InstructionText": "InGame.IDS_GarageInstruction",
                   "IconPath": "/ForzaUI;component/Textures/Data_Bound/Placeholder/garage_icon.png"},
        "activation_position": {"Position": position, "Facing": "0,0,1"},
        "map_element": {"FilterType": "destination_hub", "Position": position, "Enabled": "true"},
        "map_context": {"TitleStringID": "Map.IDS_Workshop", "DescriptionStringID": "Map.IDS_WorkshopDesc",
                        "FastTravel": "false"},
        "fast_travel": {"Enabled": "false"},
        "fast_travel_locator": {"FallbackPosition": position},
        "hud_ar_ui": {"Transform": f"1,0,0,0, 0,1,0,0, 0,0,1,0, {position},1"},
    }
    for component, settings in props.items():
        for key, value in settings.items():
            ET.SubElement(outpost, "property", component=component, id=key, value=value)

    # The map and HUD consume distinct providers, as in the Remix dealer.
    icon = ET.SubElement(root, "entity", id=ENTITY + "_minimap")
    marker = ET.SubElement(icon, "component", type="MapElementGenericProviderComponent", id="map_element")
    for key, value in {"FilterType": "garage_discovered_", "Position": position, "Enabled": "true"}.items():
        ET.SubElement(marker, "property", id=key, value=value)


def trigger_xml(height):
    root = ET.Element("triggerzones")
    zone = ET.SubElement(root, "triggerzone", type="sphere", name=ENTITY + "_zone",
                         mobile="false", delay="0", streamed="false")
    ET.SubElement(zone, "position", x=str(X), y=f"{height:.6f}", z=str(Z))
    ET.SubElement(zone, "size", x="12", y="12", z="12")
    for i, axis in enumerate(("x", "y", "z")):
        ET.SubElement(zone, f"orientation{i}", **{key: str(int(key == axis)) for key in ("x", "y", "z")})
    return xml_bytes(root)


def add_flow(root, stock_archive):
    enter = root.find("state[@id='enter']")
    index = next(i for i, node in enumerate(enter) if node.get("state") == "global.load_entity_group")
    load = ET.Element("behavior", id="LoadTriggerZone", file_name="game:\\media\\" + TRIGGER)
    ET.SubElement(load, "transition", id="success")
    ET.SubElement(load, "transition", id="failure")
    enter.insert(index, load)

    state = ET.SubElement(root, "state", id=STATE)
    wrapper = ET.SubElement(state, "behavior", id="GameControlWrapper", force_take_control="false",
                            allow_failure="true")
    ET.SubElement(wrapper, "transition", id="onFailedToTakeControl")
    steps = (
        ("in_game_ui.enter_keep_ai", {"fade_out_state": "ui_screens.show_micro_loading_screen_and_continue",
                                      "show_empty_scene_and_continue": "false", "stop_car": "true"}),
        ("", {}),
        ("global.show_homespace", {}),
        ("global.load_ui_car", {}),
        ("global.setup_ui_car_for_in_memory_homespace", {}),
        ("global.activate_ui_camera", {"car_target_preset": "CarColorSel"}),
        ("ui_screens.show_empty_scene_and_continue", {}),
        ("global.fade_in", {"time": "0.3"}),
        ("ui_screens.show_view_car_from_pause", {}),
        ("ui_screens.show_micro_loading_screen_and_continue", {}),
        ("global.deactivate_ui_camera", {}),
        ("global.unload_ui_car", {}),
        ("global.show_game_world", {}),
        ("global.unload_homespace", {}),
        ("global.reset_camera_to_player", {}),
        ("in_game_ui.online_exit_helper", {"fade": "true", "allow_panama_upsell": "false"}),
    )
    with zipfile.ZipFile(stock_archive) as stock:
        groups = {name: ET.fromstring(stock.read(name + ".xml"))
                  for name in ("in_game_ui", "global", "ui_screens")}
        for name, args in steps:
            if not name:
                ET.SubElement(state, "behavior", id="LoadHomespace", track_id="310")
                continue
            group, local = name.split(".")
            referenced = groups[group].find(f"state[@id='{local}']")
            if referenced is None:
                raise ValueError(f"Missing native state: {name}")
            parameters = {p.get("id"): p.get("value") for p in referenced.findall("parameter")}
            if args.keys() - parameters.keys() or any(v is None and k not in args for k, v in parameters.items()):
                raise ValueError(f"Invalid arguments for native state: {name}")
            ET.SubElement(state, "node", state=name, **args)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def build(pack, stock, stock_entities, output):
    media = pack / "media/mediaoverride/tracks/TopGearCPS"
    hit = ground(media)
    if not math.isfinite(hit["height"]):
        raise ValueError("Invalid ground height")
    visit = pack / "visit"
    report = json.loads((visit / "visit.json").read_text())
    group = report["lifecycle_namespace"]
    changes = {}
    for relative in (f"stateflow\\{group}.xml", f"EntityModel\\entities_{group}_native_race.xml"):
        source = visit / "mediaoverride" / relative
        root = ET.fromstring(source.read_bytes())
        if relative.startswith("stateflow"):
            add_flow(root, stock)
        else:
            add_outpost(root, group, hit["height"], stock_entities)
        changes[relative] = xml_bytes(root)
    for row in report["files"]:
        if row["media_path"] in changes:
            data = changes[row["media_path"]]
            row.update(bytes=len(data), sha256=sha(data))
    target = output / "TopGear"
    shutil.copytree(pack, target, copy_function=_link_or_copy)
    for relative, data in changes.items():
        atomic_write(target / "visit/mediaoverride" / relative, data)
    atomic_write(target / "visit/visit.json", (json.dumps(report, indent=2) + "\n").encode())
    catalog = target / "visit/media.catalog"
    # Detach the copied catalog before the shared catalog writer replaces it.
    catalog.unlink()
    write_visit_catalog(target / "visit", report, report["media_name"])
    data = trigger_xml(hit["height"])
    trigger_path = target / "media/mediaoverride" / TRIGGER
    trigger_path.parent.mkdir(parents=True)
    trigger_path.write_bytes(data)
    media_report_path = target / "media/media.json"
    media_report = json.loads(media_report_path.read_text())
    relative = "mediaoverride\\" + TRIGGER
    media_report["files"].append({"path": relative, "bytes": len(data), "sha256": sha(data),
        "media_path": TRIGGER, "game_media_path": "game:\\media\\" + TRIGGER,
        "override_relative_path": relative})
    media_catalog_path = target / "media/media.catalog"
    old_media = sha(media_catalog_path.read_bytes())
    catalog_data = media_catalog("TopGearCPS", media_report["files"])
    atomic_write(media_catalog_path, catalog_data)
    media_report["catalog_sha256"] = sha(catalog_data)
    atomic_write(media_report_path, (json.dumps(media_report, indent=2) + "\n").encode())
    ini = (target / "track.ini").read_text(encoding="utf-8-sig")
    if ini.count(old_media) != 1:
        raise ValueError("Expected one Top Gear media catalog hash")
    ini = ini.replace(old_media, sha(catalog_data))
    old = sha((visit / "media.catalog").read_bytes())
    if ini.count(old) != 1 or ini.count("StudioAutoshow = 1") != 1:
        raise ValueError("Expected the Autoshow test pack manifest")
    ini = ini.replace(old, sha(catalog.read_bytes())).replace("StudioAutoshow = 1", "StudioOutpost = 1")
    atomic_write(target / "track.ini", ini.encode())
    shutil.copy2(PROJECT.parent / "bin/TrackLoader.dll", output / "TrackLoader.dll")
    (output / "outpost.json").write_text(json.dumps({"position": [X, hit["height"], Z],
        "activation_radius": 12, "homespace_track": 310, "trigger": TRIGGER,
        "icon": "garage_discovered_", "ground": hit, "live_validated": False}, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("pack", "stock_stateflow", "stock_entities", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    build(args.pack, args.stock_stateflow, args.stock_entities, args.output)
