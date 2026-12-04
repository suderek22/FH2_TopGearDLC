"""Register the missing runway 25 markings in the release-based RC1 pack."""
import argparse
import copy
import json
from pathlib import Path
import struct

from build_media import media_catalog
from build_object_bounds import bound_record, mesh_bboxes
from build_prop_test import _copy_pack, _update_track_catalog, atomic_write, digest
from fh2_pvs import read_root60, write_root60
from fh2_world import MiniZip, Resource, read_pvs_zone60, write_minizip, write_pvs_zone60


def build(source, output):
    media = source / "media"
    report = json.loads((media / "media.json").read_text(encoding="utf-8"))
    catalog = media / report["catalog_name"]
    if digest(catalog) != report["catalog_sha256"]:
        raise ValueError("Source catalog digest mismatch")
    relative = Path(report["override_relative_path"])
    folder = media / relative
    root_path = Path("ribbon_00") / "TopGearCPS_00.pvs"
    root = read_root60((folder / root_path).read_bytes())
    chunk_map = (folder / "ChunkMap0.dat").read_bytes()
    keys = [key for key, in struct.iter_unpack("<I", chunk_map)]
    archive = MiniZip(folder / "GeoChunk0.minizip")
    lookup = {key: i for i, key in enumerate(keys)}
    # Source editor model 1323 is packed under model ID 1333.
    model = 1333
    if any(d["model_id"] == model
           for d in root["primary_draws"] + root["secondary_draws"]):
        raise ValueError("Runway 25 paint already has draw records")
    data = archive.read(lookup[0x04000000 | model])
    if any(name not in data for name in (b"RL_Number25_ID16_RDLINE_TOPG_PT09_005",
                                          b"RL_bigArrow_ID11_RDLINE_TOPG_PT09_005")):
        raise ValueError("Unexpected runway 25 paint geometry")
    donor_index, donor = next((i, d) for i, d in enumerate(root["primary_draws"]) if d["model_id"] == 628)
    index = len(root["primary_draws"])
    if index != len(root["instances"]):
        raise ValueError("Unexpected draw and instance indexing")
    draw = copy.deepcopy(donor)
    raw = bytearray.fromhex(draw["source_record"])
    struct.pack_into("<I", raw, 0, model)
    struct.pack_into("<H", raw, 12, index)
    struct.pack_into("<3f9e", raw, 27, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1)
    draw["source_record"] = raw.hex()
    draw["metadata"] = "00000000"
    root["primary_draws"].append(draw)
    root["instances"].append(copy.deepcopy(root["instances"][donor_index]))
    group = root["groups"][model]
    group["attributes"] = root["groups"][628]["attributes"].copy()
    group["distances"] = root["groups"][628]["distances"].copy()
    group["record"] = bound_record(mesh_bboxes(data))
    textures = set(group["textures"])
    instance = root["instances"][-1]
    for sets in instance["texture_slot_sets"]:
        for slots in sets:
            textures.update(slot[1] for slot in slots)
    qualities = {
        texture: 1 | (max((level + 1 for level in range(16)
                          if (0x05000000 | texture << 4 | level) in lookup), default=0) << 8)
        for texture in textures
    }
    updated_zones = {}
    for key, entry in lookup.items():
        if key >> 24 != 12:
            continue
        zone = read_pvs_zone60(archive.read(entry))
        requested = dict(zip(zone["textures"], zone["qualities"], strict=True))
        for texture, quality in qualities.items():
            requested.setdefault(texture, quality)
        zone["textures"] = sorted(requested)
        zone["qualities"] = [requested[texture] for texture in zone["textures"]]
        root["zone_maxima"][0] = max(root["zone_maxima"][0], len(zone["textures"]))
        zone["models"] = sorted(set(zone["models"]) | {model})
        zone["draws"].append(index)
        root["zone_maxima"][1] = max(root["zone_maxima"][1], len(zone["models"]))
        root["zone_maxima"][2] = max(root["zone_maxima"][2], len(zone["draws"]))
        updated_zones[entry] = write_pvs_zone60(zone)
    root_data = write_root60(root)
    assert read_root60(root_data)["primary_draws"][index]["model_id"] == model
    output.parent.mkdir(exist_ok=True, parents=True)
    _copy_pack(source, output, folder)
    target = output / "media"
    dst = target / relative
    resources = [Resource(str(i), key & 0xFFFFFF, key >> 24) for i, key in enumerate(keys)]

    def payload(resource):
        i = int(resource.name)
        return updated_zones[i] if i in updated_zones else archive.read(i)

    if write_minizip(dst / "GeoChunk0.minizip", resources, payload, archive.folders[:-1]) != chunk_map:
        raise ValueError("Paint rewrite changed the resource map")
    atomic_write(dst / root_path, root_data)
    rebuilt = MiniZip(dst / "GeoChunk0.minizip")
    for entry in updated_zones:
        zone = read_pvs_zone60(rebuilt.read(entry))
        assert zone["draws"].count(index) == 1 and model in zone["models"]
        assert textures.issubset(zone["textures"])
    for row in report["files"]:
        asset = target / row["path"]
        row["bytes"], row["sha256"] = asset.stat().st_size, digest(asset)
    catalog = target / report["catalog_name"]
    atomic_write(catalog, media_catalog(report["media_name"], report["files"]))
    report["catalog_sha256"] = digest(catalog)
    report["runway_25_paint"] = {"model": model, "draw": index, "zones": len(updated_zones)}
    atomic_write(target / "media.json", (json.dumps(report, indent=2) + "\n").encode())
    _update_track_catalog(output / "track.ini", report["catalog_sha256"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.source.resolve(), args.output.resolve())
