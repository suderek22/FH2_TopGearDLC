"""Package the FM4 studio as an Anthem-style interior route on Dunsfold."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import shutil
import struct
import tempfile
import uuid
import xml.etree.ElementTree as ET
import zipfile
import numpy as np

from build_native_room import SURFACES, encode_model, stock_model, surface
from build_studio_scene import MATERIAL, SHADER, keys, texture_descriptor, texture_hash
from build_media import media_catalog, write_native_bin_zip
from build_object_bounds import bound_record
from build_prop_test import _link_or_copy, atomic_write
from build_session import write_visit_catalog
from build_visit import xml_bytes
from collision import read_physics, write_physics
from fh2_pvs import read_root60, write_root60
from fh2_world import MiniZip, Resource, read_pvs_zone60, write_minizip, write_pvs_zone60
from prop_material_bundle import bundle
from repack_media import resident_blobs
from spatial import read_hex, zone_at
from stage_studio_outpost import ENTITY, sha

MEDIA = r"Game:\Media\tracks\TopGearCPS\bin"
# Keep the top of the studio dome below the surrounding world terrain.
ROOM = (-160.0, -55.0, 290.0)
VERSION = "0.7.4-rc14"
OUTDOOR_ROOM = (1040.0, -1.85, 80.0)
OUTDOOR_VERSION = "0.7.4-rc15"
ROUTE = 5001
FLOW = "dunsfold_garage"


def translate(row, indexes, offsets):
    for index, delta in zip(indexes, offsets, strict=True):
        row[index], = struct.unpack("<f", struct.pack("<f", row[index] + delta))


def room_surfaces(meshes):
    for chunk, label, texture in SURFACES:
        yield label, texture, surface(meshes / f"HomeSpace04out.{chunk}.obj", label)
    # Close the bottom of the panorama beneath the original turntable.
    size = 27
    pos = np.asarray([(-size, -0.12, -size), (-size, -0.12, size),
                      (size, -0.12, size), (size, -0.12, -size)], dtype="<f4")
    uv = np.asarray([(0, 0), (0, 7), (7, 7), (7, 0)], dtype="<f4")
    normals = np.asarray([(0, 1, 0)] * len(pos), dtype="<f4")
    faces = np.asarray([(0, 1, 2), (0, 2, 3)], dtype="<u2")
    yield "StudioBaseFloor", "StudioFloor", (pos, uv, normals, faces)


def studio_payloads(root, donor, project, scene):
    texture_dir = project / "build/native-textures"
    meshes = project / "build/studio-meshes"
    descriptor_start = len(root["textures"])
    slots = {}
    payloads = {}
    members = {}
    for label in dict.fromkeys(texture for _, _, texture in SURFACES):
        name = label + ".swatchbin"
        swatch = (texture_dir / name).read_bytes()
        path = MEDIA + "\\Textures\\" + name
        slot = len(root["textures"])
        slots[label] = slot
        root["textures"].append(texture_descriptor(swatch, texture_hash(path)))
        root["texture_hash_lookup"].append([texture_hash(path), slot])
        payloads[0x05000000 | slot << 4] = swatch
        members["Textures/" + name] = swatch
    root["texture_hash_lookup"].sort()
    model_start = len(root["groups"])
    first_draw = len(root["primary_draws"])
    donor_root = read_root60((donor / "ribbon_00/HomeSpace02_00.pvs").read_bytes())
    native_draw = next(d for d in donor_root["primary_draws"] if d["model_id"] == 1004)
    template = stock_model(donor)
    material_path = MEDIA + "\\" + MATERIAL
    root["materials"].append({"hash": texture_hash(material_path), "path": material_path})
    root["materials"].sort(key=lambda item: item["hash"])
    shader = next(d for d in donor_root["shaders"] if d["path"].casefold().endswith(SHADER))
    if not any(d["hash"] == shader["hash"] for d in root["shaders"]):
        root["shaders"].append(dict(shader, path=MEDIA + "\\" + SHADER))
        root["shaders"].sort(key=lambda item: item["hash"])
    with zipfile.ZipFile(donor / "bin.zip") as stock:
        members["Materials/StudioEmissive.materialbin"] = stock.read("Materials/_0x00000027.materialbin")
        for name in stock.namelist():
            if name.casefold().startswith("shaders/_0x00000002/diff1_emissive") and not name.endswith("/"):
                members[name] = stock.read(name)
        donor_manifest = ET.fromstring(stock.read("AssetManifest.xml"))

    for i, (label, texture, geom) in enumerate(room_surfaces(meshes)):
        model = model_start + i
        diffuse = MEDIA + "\\Textures\\" + texture + ".swatchbin"
        payloads[0x04000000 | model] = encode_model(template, geom, label, material_path, diffuse)
        raw = bytearray.fromhex(native_draw["source_record"])
        struct.pack_into("<I", raw, 0, model)
        struct.pack_into("<H", raw, 12, len(root["instances"]))
        struct.pack_into("<3f", raw, 27, *ROOM)
        root["primary_draws"].append(dict(native_draw, source_record=raw.hex(), model_id=model,
            source_instance_index=len(root["instances"]), position=list(ROOM)))
        root["instances"].append({"index": len(root["instances"]), "material_overrides": [],
            "texture_slot_sets": [[[[3, slots[texture], 65535], [4, slots[texture], 65535]]]]})
        box = [list(map(float, geom[0].min(axis=0))), list(map(float, geom[0].max(axis=0)))]
        root["groups"].append(dict(donor_root["groups"][1004], record=bound_record([box]),
            textures=[slots[texture]], references=[model] * 4))

    physics = read_physics(MiniZip(scene / "GeoChunk2.minizip").read(0))
    physics["name"] = "topgear_studio_floor.phys"
    translate(physics["bounds"], (0, 1, 2, 4, 5, 6), ROOM * 2)
    for key, indexes in (("additional_bounds", (0, 1, 2, 3)), ("grid", (2, 3, 4, 5))):
        translate(physics[key], indexes, (ROOM[0], ROOM[2]) * 2)
    for row in physics["vertices"]:
        translate(row, (0, 1, 2), ROOM)
    for row in physics["triangles"]:
        translate(row, (8,), (-sum(n * d for n, d in zip(row[5:8], ROOM)),))
    physics_id = len(root["root_groups"])
    physics_key = 0x01000000 | physics_id
    payloads[physics_key] = write_physics(physics)
    identity = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)
    record = struct.pack("<24f2i", *identity, *physics["bounds"][:7], 1, physics_id, 0)
    root["root_groups"].append({"record": record.hex(), "settings": None})
    node = root["header_fields"][1]
    root["header_fields"][1] += 1
    root["header_fields"][2] += 1
    root["header_fields"][3] += 1
    return payloads, members, donor_manifest, descriptor_start, first_draw, model_start, node, physics_key


def add_locators(source, target, room=ROOM, preview_height=0.25):
    locators = ET.parse(source / "ribbon_00/Locators.xml").getroot()
    for name, position in (("topgear_studio_preview", (room[0], room[1] + preview_height, room[2])),
                           ("ForzaSceneRoot001", (0, 0, 0))):
        if locators.find(f"Locator/Name[@value='{name}']") is not None:
            continue
        add_locator(locators, name, position)
    atomic_write(target / "ribbon_00/Locators.xml", xml_bytes(locators))
    route = ET.Element("TrackLocators")
    for idx, z in enumerate((-8, 0, 8)):
        position = (room[0], room[1], room[2] + z)
        add_locator(route, f"route_waypoint_{idx:03}", position)
        add_locator(route, f"route_checkpoint_{idx:03}", position)
        add_locator(route, f"route_checkpoint_{idx:03}_left", (room[0] - 4, *position[1:]))
        add_locator(route, f"route_checkpoint_{idx:03}_right", (room[0] + 4, *position[1:]))
    add_locator(route, "start_location_000", room)
    add_locator(route, "finish_line", (room[0], room[1], room[2] + 8))
    atomic_write(target / f"trackroutes/route{ROUTE}.nt", xml_bytes(route))


def add_locator(root, name, position):
    locator = ET.SubElement(root, "Locator", Version="3")
    ET.SubElement(locator, "Name", value=name)
    ET.SubElement(locator, "GUID", value=str(uuid.uuid5(uuid.NAMESPACE_URL, "TopGearCPS/" + name)))
    matrix = (*[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0], *position, 1)
    ET.SubElement(locator, "SceneTransform", {f"value._{i//4+1}{i%4+1}": str(x) for i, x in enumerate(matrix)})
    ET.SubElement(locator, "AttachTo")


def rebuild_bin(source, target, members, donor_manifest, texture_start):
    with tempfile.TemporaryDirectory() as temporary, zipfile.ZipFile(source) as original:
        tree = Path(temporary)
        names = original.namelist()
        original.extractall(tree)
        manifest = ET.parse(tree / "AssetManifest.xml").getroot()
        shader_list = manifest.find("Shaders")
        for donor in donor_manifest.findall("Shaders/Shader"):
            if donor.get("Name", "").casefold() == SHADER and not any(
                item.get("Name", "").casefold() == SHADER for item in shader_list
            ):
                shader_list.append(copy.deepcopy(donor))
        ET.SubElement(manifest.find("Materials"), "Material", Name=MATERIAL)
        texture_list = manifest.find("Textures")
        sample = next(row for row in donor_manifest.findall("Textures/Texture") if row.get("Compression") == "Bc7")
        store = tree / "TopGearCPS.stx.bin"
        resident = resident_blobs(store.read_bytes(), texture_start)
        for name, swatch in members.items():
            if not name.startswith("Textures/"):
                continue
            h = texture_hash(MEDIA + "\\" + name.replace("/", "\\"))
            width, height = struct.unpack_from("<2H", swatch, 64)
            ET.SubElement(texture_list, "Texture", dict(sample.attrib, Name=f"_0x{h:08X}.swatchbin",
                SourceHash=str(h), Width=str(width), Height=str(height), Depth="1",
                LightMapType="Default", QualityLevels="1"))
            resident.append(swatch)
        (tree / "AssetManifest.xml").write_bytes(xml_bytes(manifest))
        store.write_bytes(bundle([(b"xeTS", 1, 0, [], data) for data in resident]))
        for name, data in members.items():
            path = tree / name
            if path.exists():
                continue
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            names.append(name)
        temporary_bin = target.with_suffix(".building")
        write_native_bin_zip(tree, {name: None for name in names if not name.endswith("/")}, temporary_bin)
        temporary_bin.replace(target)


def rebuild_world(project, donor, source, target):
    root_path = Path("ribbon_00/TopGearCPS_00.pvs")
    root = read_root60((source / root_path).read_bytes())
    scene = project / "build/studio-scene/HomeSpace04"
    additions, members, manifest, tex, draw, model, node, physics_key = studio_payloads(
        root, donor, project, scene)
    selected = set()
    grid = read_hex((source / "ribbon_00/TopGearCPSout_00.hex").read_bytes())
    for x in range(-32, 33, 4):
        for z in range(-32, 33, 4):
            zone = zone_at(grid, ROOM[0] + x, ROOM[2] + z)
            if zone >= 0:
                selected.add(zone)
    if zone_at(grid, ROOM[0], ROOM[2]) not in selected:
        raise ValueError("Studio is outside the Dunsfold visibility grid")
    scene_keys = keys(source, 0)
    archive = MiniZip(source / "GeoChunk0.minizip")
    updates = {}
    for i, key in enumerate(scene_keys):
        if key >> 24 != 12 or key & 0xffffff not in selected:
            continue
        zone = read_pvs_zone60(archive.read(i))
        zone["draws"].extend(range(draw, len(root["primary_draws"])))
        zone["models"].extend(range(model, len(root["groups"])))
        zone["textures"].extend(range(tex, len(root["textures"])))
        zone["qualities"].extend([0x101] * (len(root["textures"]) - tex))
        zone["dependencies"].append([node, physics_key])
        root["header_fields"][4] = max(root["header_fields"][4], len(zone["dependencies"]))
        for j, category in enumerate(("textures", "models", "draws")):
            root["zone_maxima"][j] = max(root["zone_maxima"][j], len(zone[category]))
        updates[key] = write_pvs_zone60(zone)
    if len(updates) != len(selected) or additions.keys() & set(scene_keys):
        raise ValueError("Studio collides with existing streamed resource IDs")
    all_keys = scene_keys + list(sorted(additions))
    resources = [Resource(str(i), key & 0xffffff, key >> 24) for i, key in enumerate(all_keys)]
    def resource(entry):
        i = int(entry.name)
        key = all_keys[i]
        if key in updates:
            return updates[key]
        if key in additions:
            return additions[key]
        return archive.read(i)
    chunk = target / "GeoChunk0.minizip"
    chunk.unlink()
    lookup = write_minizip(chunk, resources, resource, folder_starts=range(len(resources)))
    atomic_write(target / "ChunkMap0.dat", lookup)
    atomic_write(target / root_path, write_root60(root))
    rebuild_bin(source / "bin.zip", target / "bin.zip", members, manifest, tex)
    add_locators(source, target)
    return {
        "visibility_zones": sorted(selected),
        "placement_count": len(root["primary_draws"]),
        "physics_count": len(root["root_groups"]),
        "runtime_node_count": root["header_fields"][1],
    }


def update_visit(pack, preview=(ROOM[0], ROOM[1] + 0.25, ROOM[2]), outdoor=False):
    visit = pack / "visit"
    report = json.loads((visit / "visit.json").read_text())
    group = report["lifecycle_namespace"]
    flow = visit / f"mediaoverride/stateflow/{group}.xml"
    entities = visit / f"mediaoverride/EntityModel/entities_{group}_native_race.xml"
    flow_xml = ET.parse(flow).getroot()
    for state in list(flow_xml.findall("state")):
        if state.get("id", "").startswith("studio_") or state.get("id") in (
            "load_studio_homespace", "place_studio_garage_ui_car", FLOW,
            "place_dunsfold_garage_car", "show_dunsfold_garage_route", "show_dunsfold_freeroam_route",
        ):
            flow_xml.remove(state)
    garage = ET.SubElement(flow_xml, "state", id=FLOW)
    wrapper = ET.SubElement(garage, "behavior", id="GameControlWrapper", force_take_control="false", allow_failure="true")
    ET.SubElement(wrapper, "transition", id="onFailedToTakeControl")
    ET.SubElement(garage, "behavior", id="SystemSpeechEventWrapper", context="GenericUIMenu")
    ET.SubElement(garage, "behavior", id="NetworkForceLocalCarToPrivateUniverseWrapper")
    steps = [
        ("in_game_ui.enter_keep_ai", {"fade_out_state": "ui_screens.show_micro_loading_screen_and_continue",
                                      "show_empty_scene_and_continue": "false"}),
        ("global.enable_mixer_snapshot", {"snapshot": "FLOW_Garage"}),
        ("global.set_ui_car_from_player_car", {}),
        ("global.switch_render_mode_frontend", {}),
        ("place_dunsfold_garage_car", {}),
        ("show_dunsfold_garage_route", {}),
        ("garage.load_and_start_looping_cutscene", {}),
        ("ui_screens.show_empty_scene_and_continue", {}),
        ("global.show_game_world", {}),
        ("global.fade_in", {"time": "0.3"}),
        ("garage.root_internal", {"place_and_setup_ui_car_state": "place_dunsfold_garage_car"}),
        ("ui_screens.show_micro_loading_screen_and_continue", {}),
        ("garage.stop_cutscene", {"cutscene_component_id": "loop_cutscene"}),
        ("garage.unload_cutscene", {"cutscene_component_id": "loop_cutscene"}),
        ("global.disable_mixer_snapshot", {"snapshot": "FLOW_Garage"}),
        ("global.switch_render_mode_race", {}),
        ("show_dunsfold_freeroam_route", {}),
        ("global.close_ui_car_door", {}),
        ("global.setup_ui_car_for_driving", {}),
        ("global.unset_ui_car_from_player_car", {}),
        ("global.restore_car_position", {}),
        ("global.reset_camera_to_player", {}),
        ("ui_screens.show_hud_and_continue", {}),
        ("global.resume_all_huds", {}),
        ("global.release_parking_brake_human", {}),
        ("global.enable_car_control", {}),
        ("global.unblock_pause_entry", {}),
        ("global.fade_in", {}),
    ]
    for state, args in steps:
        ET.SubElement(garage, "node", state=state, **args)
        if outdoor and state == "global.show_game_world":
            ET.SubElement(garage, "node", state="global.wait_for_streaming_around_local_human_car")
    for state, entity in (("show_dunsfold_garage_route", "garage"),
                          ("show_dunsfold_freeroam_route", "route")):
        route_state = ET.SubElement(flow_xml, "state", id=state)
        ET.SubElement(route_state, "behavior", id="ComponentMethodCall", entity_id="track_route/" + entity,
                      component_id="route_presentation", method="ApplyRouteChange")
    placement = ET.SubElement(flow_xml, "state", id="place_dunsfold_garage_car")
    ET.SubElement(placement, "node", state="global.place_ui_car_at_locator",
                  entity_id="track_route/" + ENTITY, locator_component_id="car_place")
    ET.SubElement(placement, "node", state="global.setup_ui_car_for_festival_garage")
    entity_xml = ET.parse(entities).getroot()
    for name in ("garage", "route"):
        existing = entity_xml.find(f"entity[@id='{name}']")
        if existing is not None:
            entity_xml.remove(existing)
    entrance = entity_xml.find(f"entity[@id='{ENTITY}']")
    for component, name, value in (
        ("activation_state_machine", "TargetFlow", group + "." + FLOW),
        ("car_place", "FallbackPosition", ",".join(map(str, preview))),
    ):
        entrance.find(f"property[@component='{component}'][@id='{name}']").set("value", value)
    if outdoor:
        entrance.find("property[@component='map_element'][@id='FilterType']").set("value", "dunsfold_garage_world")
        # Keep the stock AR and 2D HUD providers on the same prompt. The
        # native garage's ShownOnHUD binding hands off between the two.
        entrance.find("property[@component='prompt'][@id='TriggerRadius']").set("value", "60")
        marker = entity_xml.find(f"entity[@id='{ENTITY}_minimap']/component/property[@id='FilterType']")
        marker.set("value", "dunsfold_garage_hud")
    interior = ET.SubElement(entity_xml, "entity", id="garage", template="in_game_functional_location")
    ET.SubElement(interior, "property", component="route_presentation", id="RouteId", value=str(ROUTE))
    ET.SubElement(interior, "property", component="loop_cutscene", id="FileName", value=r"Autoshow\autoshow_cameras_01.xml")
    route = ET.SubElement(entity_xml, "entity", id="route")
    presentation = ET.SubElement(route, "component", type="RoutePresentationComponent", id="route_presentation")
    for name, value in (("RouteId", "0"), ("IsInterior", "false"), ("SetAutomatically", "false")):
        ET.SubElement(presentation, "property", id=name, value=value)
    for path, xml in ((flow, flow_xml), (entities, entity_xml)):
        payload = xml_bytes(xml)
        atomic_write(path, payload)
        local = str(path.relative_to(visit / "mediaoverride"))
        next(row for row in report["files"] if row["media_path"] == local).update(
            bytes=len(payload), sha256=sha(payload))
    atomic_write(visit / "visit.json", (json.dumps(report, indent=2) + "\n").encode())
    (visit / "media.catalog").unlink()
    write_visit_catalog(visit, report, report["media_name"])
    return sha((visit / "media.catalog").read_bytes())


def build_map_profiles(stock, output):
    output.mkdir()
    for filename, vanilla_type, custom_type in (
        ("MapProfileHud.xml", "garage_discovered_", "dunsfold_garage_hud"),
        ("MapProfilePauseMenu.xml", "garage_discovered", "dunsfold_garage_world"),
        ("MapProfileTest.xml", "garage_discovered", "dunsfold_garage_world"),
    ):
        profile = ET.parse(stock / filename).getroot()
        for parent in profile.iter():
            group = parent.find(f"Group/Filter[@tag='type'][@value='{vanilla_type}']/..")
            if group is not None:
                break
        else:
            raise ValueError("Stock Garage symbolizer is missing from " + filename)
        small = copy.deepcopy(group)
        small.set("name", custom_type)
        small.find("Filter[@tag='type']").set("value", custom_type)
        for name in ("DynamicSize", "DynamicSnapSize"):
            for size in small.findall(f"Symbolizer/{name}"):
                size.set("value", format(float(size.get("value")) / 2, "g"))
        parent.append(small)
        atomic_write(output / filename, xml_bytes(profile))


def build(baseline, donor, output, outdoor=False):
    project = Path(__file__).resolve().parent
    relative = Path("fh2-mods/CustomTracks/TopGear")
    media = Path("media/mediaoverride/tracks/TopGearCPS")
    source = baseline / relative / media
    shutil.copytree(baseline, output, copy_function=_link_or_copy)
    pack = output / relative
    if outdoor:
        add_locators(source, pack / media, OUTDOOR_ROOM, preview_height=0)
        build_map_profiles(donor.parents[1] / "ui", output / "fh2-mods/TrackLoaderMapProfiles")
        ini = output / "fh2-mods/TrackLoader.ini"
        atomic_write(ini, ini.read_bytes().replace(b"[Debug]", b"[Debug]\nDisableTrackBorders=0"))
        world = {"visibility_zones": []}
        visit_hash = update_visit(pack, OUTDOOR_ROOM, outdoor=True)
    else:
        world = rebuild_world(project, donor, source, pack / media)
        visit_hash = update_visit(pack)

    sql = pack / "registration.sql"
    registration, separator, _ = sql.read_text().partition("CREATE TEMP TABLE TopGearStudioGuard")
    if not separator:
        raise ValueError("Expected rc10 homespace registration")
    atomic_write(sql, registration.rstrip().encode() + b"\n")
    report_file = pack / "media/media.json"
    report = json.loads(report_file.read_text())
    new = rf"mediaoverride\tracks\TopGearCPS\trackroutes\route{ROUTE}.nt"
    if not any(row["path"] == new for row in report["files"]):
        virtual = new.removeprefix("mediaoverride\\")
        report["files"].append({"path": new, "media_path": virtual,
            "game_media_path": "game:\\media\\" + virtual, "override_relative_path": new})
    for row in report["files"]:
        path = pack / "media" / row["path"]
        row["bytes"] = path.stat().st_size
        with path.open("rb") as stream:
            row["sha256"] = hashlib.file_digest(stream, "sha256").hexdigest()
    catalog = media_catalog("TopGearCPS", report["files"])
    report["catalog_sha256"] = sha(catalog)
    zones = world.pop("visibility_zones")
    report.update(world)
    report["garage"] = {"route": ROUTE, "preview": OUTDOOR_ROOM if outdoor else ROOM,
                        "visibility_zones": zones, "live_verified": False}
    atomic_write(pack / "media/media.catalog", catalog)
    atomic_write(report_file, (json.dumps(report, indent=2) + "\n").encode())
    ini_path = pack / "track.ini"
    ini = ini_path.read_text(encoding="utf-8-sig")
    replacements = {"Version": OUTDOOR_VERSION if outdoor else VERSION, "CatalogSha256": sha(catalog),
                    "VisitCatalogSha256": visit_hash, "RegistrationSha256": sha(sql.read_bytes())}
    lines = []
    for line in ini.splitlines():
        name = line.partition("=")[0].strip()
        if name == "StudioOutpost":
            lines.append("GarageTrace = 1")
        else:
            lines.append(f"{name} = {replacements[name]}" if name in replacements else line)
    atomic_write(ini_path, ("\n".join(lines) + "\n").encode())
    print(f"Built Dunsfold garage route {ROUTE} in {len(zones)} visibility zones")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("baseline", "donor", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--outdoor", action="store_true")
    args = parser.parse_args()
    build(args.baseline, args.donor, args.output, args.outdoor)
