"""Build FH2 model, material and streaming resources for the studio room."""
import argparse
import json
import math
from pathlib import Path
import shutil
import struct
import sys
import zipfile
import zlib

import numpy as np

PROJECT = Path(__file__).resolve().parent
sys.path[:0] = [str(PROJECT.parent), str(PROJECT.parents[1] / "CarPackStudio")]

from build_geometry import validate_container
from cps.model import load_model
from fh2_world import MiniZip, Resource, RESOURCE_MODEL, RESOURCE_TEXTURE, write_minizip
from prop_material_bundle import blobs, bundle, material_reference

MEDIA = r"Game:\Media\tracks\homespace04\bin"
SURFACES = (
    ("00009", "SkyDome", "StudioPanorama"),
    ("00008", "SkyFloor", "StudioFloor"),
    ("00008", "Ring", "StudioFloor"),
)


def read_surfaces(path):
    positions, uvs, normals, groups = [], [], [], {}
    for line in path.read_text().splitlines():
        tag, *fields = line.split()
        if tag == "v":
            positions.append(tuple(map(float, fields)))
        elif tag == "vt":
            u, v = map(float, fields)
            uvs.append((u, 1 - v))
        elif tag == "vn":
            normals.append(tuple(map(float, fields)))
        elif tag == "usemtl":
            faces = groups.setdefault(fields[0], [])
        elif tag == "f":
            faces.append(tuple(tuple(int(index) - 1 for index in ref.split("/")) for ref in fields))
    return positions, uvs, normals, groups


def surface(path, material):
    positions, uvs, normals, groups = read_surfaces(path)
    face_refs = groups[material]
    keys = dict.fromkeys(ref for face in face_refs for ref in face)
    keys = {ref: index for index, ref in enumerate(keys)}
    pos = np.asarray([positions[ref[0]] for ref in keys], dtype="<f4")
    uv = np.asarray([uvs[ref[1]] for ref in keys], dtype="<f4")
    faces = np.asarray([[keys[ref] for ref in face] for face in face_refs], dtype="<u2")
    if len(next(iter(keys))) == 3:
        vectors = np.asarray([normals[ref[2]] for ref in keys], dtype="<f4")
    else:
        vectors = np.zeros_like(pos)
        a, b, c = pos[faces].transpose(1, 0, 2)
        face_normals = np.cross(b - a, c - a)
        for corner in faces.T:
            np.add.at(vectors, corner, face_normals)
        lengths = np.linalg.norm(vectors, axis=1)
        vectors[lengths == 0] = (0, 1, 0)
        vectors /= np.linalg.norm(vectors, axis=1)[:, None]
    return pos, uv, vectors, faces


def stock_model(track):
    keys = [key for key, in struct.iter_unpack("<I", (track / "ChunkMap0.dat").read_bytes())]
    archive = MiniZip(track / "GeoChunk0.minizip")
    return list(blobs(archive.read(keys.index(0x040003EC))))


def metadata(tag, value):
    return tag, len(value) << 4, value


def encode_model(template, geometry, label, material_path, texture_path):
    positions, uv, normals, faces = geometry
    vertex_count = len(positions)
    index_count = faces.size
    if vertex_count >= 0xFFFF or not np.isfinite(uv).all():
        raise ValueError("Mesh exceeds supported FH2 buffer limits")
    box = np.concatenate((positions.min(axis=0), positions.max(axis=0))).tobytes()
    named = metadata(b"emaN", label.encode("ascii"))
    bounds = metadata(b"xoBB", box)
    ident = metadata(b"  dI", bytes(4))
    pos_id = metadata(b"  dI", b"\xff" * 4)
    hash_value = zlib.crc32(texture_path.lower().encode("ascii"))
    layout = next(part for part in template if part[0] == b"yaLV")
    mesh = bytearray(next(part[-1] for part in template if part[0] == b"hseM"))
    # Match the rigid single-mesh headers in native Anthem models.
    mesh[4:8] = b"\xff\xff\x1e\xff"
    struct.pack_into("<4I", mesh, 0x19, 0, 0, index_count, len(faces))
    struct.pack_into("<I", mesh, 0x2D, vertex_count)
    struct.pack_into("<8i", mesh, 0x39, -1, 0, 12, 0, 0, 1, 20, 0)
    # Texture coordinates can extend slightly beyond the unit square at the seam.
    # Store them using the native per-channel scale and offset fields.
    uv_min = uv.min(axis=0)
    uv_range = uv.max(axis=0) - uv_min
    uv_range[uv_range == 0] = 1
    uv16 = np.rint(np.clip((uv - uv_min) / uv_range, 0, 1) * 65535).astype("<u2")
    transform = (uv_range[0], uv_min[0], uv_range[1], uv_min[1])
    struct.pack_into("<12f", mesh, 0x6D, *transform, *transform, *transform)
    stream = np.empty(vertex_count, dtype=[("normal", "<f2", 4), ("uv", "<u2", (3, 2))])
    stream["normal"][:, :3] = normals
    stream["normal"][:, 3] = 0
    stream["uv"] = uv16[:, None, :]
    indices = struct.pack("<IIHHI", index_count, index_count * 2, 2, 1, 57) + faces.tobytes()
    vertex_positions = struct.pack("<IIHHI", vertex_count, vertex_count * 12, 12, 1, 6) + positions.tobytes()
    vertex_attributes = struct.pack("<IIHHI", vertex_count, vertex_count * 20, 20, 4, 10) + stream.tobytes()
    return bundle([
        (b"ItaM", 1, 0, [named, ident], material_reference(material_path, texture_path)),
        (b"hseM", 1, 7, [named, bounds], bytes(mesh)),
        (b"BdnI", 1, 0, [ident], indices),
        layout,
        (b"BreV", 1, 0, [pos_id], vertex_positions),
        (b"BreV", 1, 0, [ident], vertex_attributes),
        (b"ldoM", 1, 1, [bounds, metadata(b"feRT", struct.pack("<2I", 1, hash_value))],
         struct.pack("<7H", 1, 3, 1, 1, 0, 0, 0xFFFF)),
    ])


def build(track, meshes, textures, output):
    template = stock_model(track)
    data, resources, report = {}, [], []
    with zipfile.ZipFile(track / "bin.zip") as native:
        material = native.read("Materials/_0x00000027.materialbin")
        if b"diff1_emissive.shaderbin" not in material:
            raise ValueError("Stock donor material is missing the expected shader")
    for index, (chunk, label, texture) in enumerate(SURFACES):
        name = f"HomeSpace04out.{index:05d}.modelbin"
        geometry = surface(meshes / f"HomeSpace04out.{chunk}.obj", label)
        diffuse = MEDIA + f"\\Textures\\{texture}.swatchbin"
        data[name] = encode_model(template, geometry, label, MEDIA + r"\Materials\StudioEmissive.materialbin", diffuse)
        validate_container(data[name])
        decoded, = load_model(data[name]).meshes
        if not np.array_equal(decoded.pos, geometry[0]) or not np.array_equal(decoded.tris, geometry[3]):
            raise ValueError(f"FH2 model round trip failed: {name}")
        resources.append(Resource(name, index, RESOURCE_MODEL))
        report.append({"model_id": index, "name": name, "surface": label,
                       "vertices": len(decoded.pos), "triangles": len(decoded.tris),
                       "texture": diffuse, "bounds": list(decoded.bbox)})
    for index, name in enumerate(dict.fromkeys(texture for _, _, texture in SURFACES)):
        name += ".swatchbin"
        data[name] = (textures / name).read_bytes()
        validate_container(data[name], texture=True)
        resources.append(Resource(name, index << 4, RESOURCE_TEXTURE))
    output.mkdir(parents=True)
    support = output / "bin"
    (support / "Materials").mkdir(parents=True)
    (support / "Textures").mkdir()
    (support / "Materials/StudioEmissive.materialbin").write_bytes(material)
    for name in sorted(textures.glob("*.swatchbin")):
        shutil.copyfile(name, support / "Textures" / name.name)
    chunk = output / "GeoChunk0.minizip"
    lookup = write_minizip(chunk, resources, lambda resource: data[resource.name])
    (output / "ChunkMap0.dat").write_bytes(lookup)
    archive = MiniZip(chunk)
    if len(archive.entries) != len(resources):
        raise ValueError("Native chunk resource count mismatch")
    for index, resource in enumerate(resources):
        if archive.read(index) != data[resource.name] or lookup[index*4:index*4+4] != resource.lookup():
            raise ValueError(f"Native chunk round trip failed: {resource.name}")
    (output / "room.json").write_text(json.dumps({
        "track_id": 310, "media_name": "HomeSpace04", "models": report,
        "texture_resources": [{"name": row.name, "id": row.resource_id}
                              for row in resources if row.kind == RESOURCE_TEXTURE],
        "layout": "Offline geometry/material component",
        "requires": ["FH2 root and zone texture descriptors", "collision and camera setup",
                     "live verification of donor shader and material bindings"],
    }, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("donor_track", type=Path)
    parser.add_argument("mesh_exports", type=Path)
    parser.add_argument("texture_exports", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.donor_track, args.mesh_exports, args.texture_exports, args.output)
