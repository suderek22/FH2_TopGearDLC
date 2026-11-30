"""Assemble an offline-verifiable FH2 HomeSpace04 load candidate."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import shutil
import struct
import xml.etree.ElementTree as ET
import zipfile
import zlib

from build_native_room import MEDIA
from build_bindings import bind_zones
from build_environment import static_test_companions
from build_media import validate_media, verify_native_bin_zip, write_native_bin_zip
from build_object_bounds import bound_record
from collision import ground_hits, physics_templates, read_collision, surface_names, write_physics
from fh2_pvs import read_root60, write_root60
from fh2_world import MiniZip, Resource, write_minizip, write_pvs_zone60
from prop_material_bundle import bundle
from repack_media import resident_blobs
from spatial import steps, write_hex, zone_at

NAME = "HomeSpace04"
IDENTITY = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)
SHADER = r"shaders\_0x00000002\diff1_emissive.shaderbin"
MATERIAL = r"materials\StudioEmissive.materialbin"


def texture_hash(path):
    return zlib.crc32(path.lower().encode("ascii"))


def keys(directory, chunk):
    return [key for key, in struct.iter_unpack("<I", (directory / f"ChunkMap{chunk}.dat").read_bytes())]


def save_chunk(output, number, entries):
    resources = [Resource(f"{key:08x}", key & 0xFFFFFF, key >> 24) for key in entries]
    path = output / f"GeoChunk{number}.minizip"
    lookup = write_minizip(path, resources, lambda resource: entries[int(resource.name, 16)])
    (output / f"ChunkMap{number}.dat").write_bytes(lookup)
    archive = MiniZip(path)
    if list(entries) != keys(output, number) or len(archive.entries) != len(entries):
        raise ValueError(f"Chunk {number} resource table did not round-trip")
    if any(archive.read(index) != payload for index, payload in enumerate(entries.values())):
        raise ValueError(f"Chunk {number} resource data did not round-trip")


def texture_descriptor(swatch, key):
    if swatch[:4] != b"burG" or swatch[76:83] != bytes.fromhex("0101002e0100b8"):
        raise ValueError("Expected single-mip BC7 studio swatch")
    width, height = struct.unpack_from("<2H", swatch, 64)
    return (struct.pack("<2I4HI", key, 0x1000, width, height, 1, 1, len(swatch) - 83)
            + swatch[79:83] + struct.pack("<I", 0x10000000) + bytes(28)).hex()


def geometry(donor, room, report, root):
    stock = MiniZip(donor / "GeoChunk0.minizip")
    stock_keys = keys(donor, 0)
    room_archive = MiniZip(room / "GeoChunk0.minizip")
    # Keep native specular and diffuse probes in the stock slot order.
    payloads = {0x05000000 | (i << 4): stock.read(stock_keys.index(0x05000000 | (i << 4)))
                for i in range(2)}
    textures = root["textures"][:2]
    hashes = [[struct.unpack_from("<I", bytes.fromhex(row))[0], i] for i, row in enumerate(textures)]
    slots = {}
    for index, key in enumerate(keys(room, 0)):
        data = room_archive.read(index)
        if key >> 24 == 5:
            texture = report["texture_resources"][(key & 0xFFFFFF) >> 4]
            path = MEDIA + "\\Textures\\" + texture["name"]
            slot = len(textures)
            slots[path] = slot
            h = texture_hash(path)
            textures.append(texture_descriptor(data, h))
            hashes.append([h, slot])
            key += 2 << 4
        payloads[key] = data
    return dict(sorted(payloads.items())), textures, sorted(hashes), slots


def make_root(stock, report, textures, hashes, slots, physical, grid):
    native_draw = next(row for row in stock["primary_draws"] if row["model_id"] == 1004)
    root = copy.deepcopy(stock)
    zone_count = len(grid["coordinates"])
    floor = physical["bounds"]
    pvs = {"record": struct.pack("<24f2i", *IDENTITY, *floor[:7], 1, 0, 0).hex(), "settings": None}
    room_bounds = [min(model["bounds"][axis] for model in report["models"]) for axis in range(3)]
    room_bounds += [max(model["bounds"][axis] for model in report["models"]) for axis in range(3, 6)]
    root.update(header_fields=[0, zone_count + 1, 1, 1, 1], root_groups=[pvs],
                spatial_bounds=[room_bounds[0], room_bounds[2], room_bounds[3], room_bounds[5],
                                grid["radius"], grid["radius"]],
                spatial_keys=[], spatial_maps=[[], []], zone_lookup=[], zone_count=zone_count,
                ranges=[[zone_count, 0, 0], [1, zone_count, 1], [1, zone_count+1, 2], [1, zone_count+2, 3]],
                has_atlas=False, textures=textures, texture_hash_lookup=hashes, instances=[], groups=[],
                primary_draws=[], secondary_draws=[], objects=[], object_index_maps=[[], [], []],
                scene=NAME+"out", scene_flags=[*stock["scene_flags"][:2], True], zone_u16_data=None,
                zone_maxima=[len(textures), len(report["models"]), len(report["models"])])
    root["shaders"] = [dict(row, path=MEDIA + "\\" + SHADER) for row in stock["shaders"]
                       if row["path"].endswith("\\" + SHADER)]
    if len(root["shaders"]) != 1:
        raise ValueError("Native emissive shader binding is missing")
    mat = MEDIA + "\\" + MATERIAL
    root["materials"] = [{"hash": texture_hash(mat), "path": mat}]
    for index, model in enumerate(report["models"]):
        raw = bytearray.fromhex(native_draw["source_record"])
        struct.pack_into("<I", raw, 0, index)
        struct.pack_into("<H", raw, 12, index)
        root["primary_draws"].append(dict(native_draw, source_record=raw.hex(), model_id=index,
                                          source_instance_index=index))
        root["instances"].append({"index": index, "material_overrides": [],
                                  "texture_slot_sets": [[[[3, 0, 65535], [4, 1, 65535]]]]})
        box = model["bounds"]
        root["groups"].append(dict(stock["groups"][1004], record=bound_record([(box[:3], box[3:])]),
                                   textures=[slots[model["texture"]]], references=[index]*4))
    return root


def support_files(donor, room, root, payloads, output):
    support = output / "bin"
    shutil.copytree(room / "bin", support)
    store_data = [payloads[0x05000000 | (i << 4)] for i in range(len(root["textures"]))]
    store = bundle([(b"xeTS", 1, 0, [], data) for data in store_data])
    if resident_blobs(store, len(store_data)) != store_data:
        raise ValueError("Texture resident store did not round-trip")
    (support / (NAME + ".stx.bin")).write_bytes(store)
    with zipfile.ZipFile(donor / "bin.zip") as archive:
        manifest = ET.fromstring(archive.read("AssetManifest.xml"))
        for name in archive.namelist():
            if name.casefold().startswith("shaders/_0x00000002/") and not name.endswith("/"):
                path = support / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(archive.read(name))
    catalog = ET.Element("AssetManifest")
    shaders = ET.SubElement(catalog, "Shaders")
    materials = ET.SubElement(catalog, "Materials")
    tex_nodes = ET.SubElement(catalog, "Textures")
    ET.SubElement(catalog, "Models")
    donor_shader = next(row for row in manifest.findall("./Shaders/Shader")
                        if row.get("Name", "").casefold() == SHADER)
    shaders.append(donor_shader)
    ET.SubElement(materials, "Material", Name=MATERIAL)
    donor_textures = {row.get("Name", "").casefold(): row for row in manifest.findall("./Textures/Texture")}
    donor_sample = next(row for row in donor_textures.values() if row.get("Compression") == "Bc7")
    for index, descriptor in enumerate(root["textures"]):
        h, = struct.unpack_from("<I", bytes.fromhex(descriptor))
        name = f"_0x{h:08X}.swatchbin"
        if index < 2:
            tex_nodes.append(donor_textures[name.casefold()])
        else:
            ET.SubElement(tex_nodes, "Texture", dict(donor_sample.attrib, Name=name, SourceHash=str(h),
                                                    Width="1024", Height="1024", Depth="1",
                                                    LightMapType="Default", QualityLevels="1"))
    (support / "AssetManifest.xml").write_bytes(ET.tostring(catalog, encoding="utf-8", xml_declaration=True))


def build(donor, room, source, output):
    stock = read_root60((donor / "ribbon_00/HomeSpace02_00.pvs").read_bytes())
    report = json.loads((room / "room.json").read_text())
    ribbon_source = source / "Ribbon_00"
    world = read_collision((ribbon_source / "homespace04_track_00.col").read_bytes())
    surfaces = surface_names(donor.parent.parent / "physics/surfaceTypes.xml")
    physical, = physics_templates(world, {0: surfaces.index("Asphalt"), 9: surfaces.index("Invisible")})
    physical["name"] = "homespace04_cell0000.phys"
    ground = ground_hits(world, 0, 0)
    if not ground or abs(ground[0]["height"]) > 0.02:
        raise ValueError("Studio origin has no expected floor collision")
    payloads, textures, hashes, slots = geometry(donor, room, report, stock)
    dome = report["models"][0]["bounds"]
    # The room fits comfortably inside a single 100 m cell centred on the car.
    radius = 100.0
    grid = {"version": 101, "radius": radius, "origin": [-radius, -steps(radius)[1] / 2],
            "columns": 1, "rows": 1, "coordinates": [[0, 0]], "cells": [0], "neighbor_masks": [0]}
    origin_zone = zone_at(grid, 0, 0)
    if origin_zone == -1 or any(zone_at(grid, x, z) != origin_zone for x in (dome[0], dome[3])
                                for z in (dome[2], dome[5])):
        raise ValueError("Studio extent falls outside its chosen visibility cell")
    root = make_root(stock, report, textures, hashes, slots, physical, grid)
    ids = list(range(len(report["models"])))
    zone = {"draws": [0xC0000000 | i for i in ids], "models": ids, "textures": list(range(len(textures))),
            "qualities": [0x101]*len(textures), "dependencies": [], "auxiliary": [], "final": []}
    zones, lookup, _ = bind_zones([zone]*len(grid["coordinates"]), [0])
    output.mkdir(parents=True)
    ribbon = output / "ribbon_00"
    ribbon.mkdir()
    save_chunk(output, 0, payloads)
    save_chunk(output, 1, {0x0C000000 | i: write_pvs_zone60(row) for i, row in enumerate(zones)})
    save_chunk(output, 2, {0x01000000: write_physics(physical)})
    root_data = write_root60(root)
    if write_root60(read_root60(root_data)) != root_data:
        raise ValueError("Studio FPVS root did not round-trip")
    (ribbon / (NAME + "_00.pvs")).write_bytes(root_data)
    (ribbon / (NAME + "out_00.hex")).write_bytes(write_hex(grid))
    (output / "PVSZLookup.dat").write_bytes(struct.pack(f"<{len(lookup)}I", *lookup))
    (output / "ChunkAssign.dat").write_bytes(struct.pack(f"<{len(lookup)+2}I", 100, len(lookup), *([1]*len(lookup))))
    for name in ("Locators.xml", "PreRaceCams.xml", "TrackSegCams.xml", "TriggerVolumes.xml", "GameObjs.xml"):
        shutil.copyfile(donor / "ribbon_00" / name, ribbon / name)
    for name in ("TrackSettings.xml", "smoke.dds"):
        shutil.copyfile(donor / name, output / name)
    companions, _ = static_test_companions((ribbon_source / "collobjs.xml").read_bytes())
    for name, content in companions.items():
        (output / name).write_bytes(content)
    support_files(donor, room, root, payloads, output)
    result = validate_media(output, NAME)
    support = output / "bin"
    names = {str(path.relative_to(support)).replace("\\", "/"): path.read_bytes()
             for path in support.rglob("*") if path.is_file()}
    write_native_bin_zip(support, names, output / "bin.zip")
    verify_native_bin_zip(output / "bin.zip", [(name, hashlib.sha256(data).hexdigest())
                                                for name, data in names.items()])
    return dict(result, track_id=310, environment_id=39, origin_zone=origin_zone, origin_ground=ground,
                live_load_verified=False)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("donor", "room", "source", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    result = build(args.donor, args.room, args.source, args.output)
    (args.output.parent / "scene.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))
