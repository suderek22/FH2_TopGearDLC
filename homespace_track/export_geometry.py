"""Extract FM4 studio geometry as OBJ with source material names and UVs.

RMB field layout cross-checked with Mike Davis's Forza Studio track reader:
https://github.com/FMdangaina/ForzaStudio-EVO/tree/HEAD/ForzaStudio
"""
import argparse
import io
import json
import math
from pathlib import Path
import struct

SOURCE = Path(__file__).resolve().parent / "source/HomeSpace04/bin"


def read(stream, fmt):
    decoder = struct.Struct(">" + fmt)
    return decoder.unpack(stream.read(decoder.size))


def name(stream):
    size, = read(stream, "I")
    return stream.read(size).decode("ascii")


def expect(stream, *expected):
    if read(stream, f"{len(expected)}I") != expected:
        raise ValueError(f"Unexpected RMB tag at {stream.tell():#x}")


def triangles(indices, mode):
    if mode == 4:
        if len(indices) % 3:
            raise ValueError("Incomplete RMB triangle list")
        yield from zip(indices[::3], indices[1::3], indices[2::3])
        return
    if mode != 6:
        raise ValueError(f"Unsupported RMB primitive type {mode}")
    strip = []
    for index in indices:
        if index == 0xFFFF:
            strip.clear()
            continue
        strip.append(index)
        if len(strip) >= 3:
            a, b, c = strip[-3:]
            if len({a, b, c}) == 3:
                yield (a, b, c) if len(strip) % 2 else (b, a, c)


def normal(word):
    result = []
    for shift in (0, 10, 20):
        component = (word >> shift) & 1023
        signed = component - 1024 if component >= 512 else component
        result.append(max(-1.0, signed / 511))
    return result


def export_rmb(path, output):
    stream = io.BytesIO(path.read_bytes())
    expect(stream, 6)
    stream.seek(0x74)
    count, = read(stream, "I")
    sections = []
    vertex_base = uv_base = normal_base = 1
    obj = [f"# {path.name}"]
    for _ in range(count):
        expect(stream, 1)
        read(stream, "12f")
        expect(stream, 1)
        section = name(stream)
        expect(stream, 2)
        vertex_count, stride = read(stream, "2I")
        if stride not in (12, 16, 28, 32):
            raise ValueError(f"Unsupported RMB vertex stride {stride}")
        vertices = [stream.read(stride) for _ in range(vertex_count)]
        positions = [struct.unpack_from(">3f", vertex) for vertex in vertices]
        if any(not math.isfinite(x) for position in positions for x in position):
            raise ValueError(f"Invalid position in {section}")
        expect(stream, 1)
        primitive_count, = read(stream, "I")
        for primitive in range(primitive_count):
            expect(stream, 1, 2)
            material = name(stream)
            lod, mode, *_ = read(stream, "8I")
            read(stream, "4f")
            u0, v0, us, vs = read(stream, "4f")
            expect(stream, 3)
            index_count, index_stride = read(stream, "2I")
            if index_stride != 2:
                raise ValueError(f"Unsupported RMB index stride {index_stride}")
            indices = read(stream, f"{index_count}H")
            read(stream, "I")
            faces = list(triangles(indices, mode))
            if not faces or max(max(face) for face in faces) >= vertex_count:
                raise ValueError(f"Invalid index in {section}")
            obj.extend((f"o {section}_{primitive}", f"usemtl {material}"))
            obj.extend("v {:.9g} {:.9g} {:.9g}".format(*point) for point in positions)
            has_uv = stride != 12
            has_normal = stride in (28, 32)
            if has_uv:
                uv_at = 12 if stride == 16 else 16
                for vertex in vertices:
                    u, v = struct.unpack_from(">2H", vertex, uv_at)
                    obj.append(f"vt {u0 + us * u / 65535:.9g} {1 - (v0 + vs * v / 65535):.9g}")
            if has_normal:
                for vertex in vertices:
                    packed, = struct.unpack_from(">I", vertex, 12)
                    obj.append("vn {:.9g} {:.9g} {:.9g}".format(*normal(packed)))
            for face in faces:
                refs = []
                for index in face:
                    v = vertex_base + index
                    uv = uv_base + index
                    n = normal_base + index
                    refs.append(f"{v}/{uv}/{n}" if has_normal else f"{v}/{uv}" if has_uv else str(v))
                obj.append("f " + " ".join(refs))
            sections.append({"object": section, "material": material, "lod": lod,
                             "vertices": vertex_count, "vertex_stride": stride,
                             "triangles": len(faces),
                             "minimum": [min(axis) for axis in zip(*positions)],
                             "maximum": [max(axis) for axis in zip(*positions)]})
            if stride == 32:
                sections[-1]["secondary_uv_raw"] = [struct.unpack_from(">2H", vertex, 20)
                                                    for vertex in vertices]
            vertex_base += vertex_count
            uv_base += vertex_count if has_uv else 0
            normal_base += vertex_count if has_normal else 0
    (output / (path.name.removesuffix(".rmb.bin") + ".obj")).write_text("\n".join(obj) + "\n")
    return {"source": path.name, "primitives": sections, "material_tail_offset": stream.tell()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True)
    result = [export_rmb(path, args.output) for path in sorted(SOURCE.glob("*.rmb.bin"))]
    (args.output / "geometry.json").write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()
