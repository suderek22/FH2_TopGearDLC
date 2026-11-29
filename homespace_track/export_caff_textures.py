"""Decode the studio's three CAFF textures into editing intermediates."""
import argparse
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image

from prepare_studio import ROOT, dds, tiled_offset


def decode(path, output):
    data = path.read_bytes()
    if (data[:17] != b"CAFF21.11.05.0034" or data[0x190:0x198] != b"texture\0"
            or data[0x50:0x55] != b".data" or data[0x78:0x7C] != b".gpu"):
        raise ValueError(f"Unsupported CAFF layout: {path.name}")
    size, = struct.unpack_from(">I", data, 0x88)
    descriptor, = struct.unpack_from(">I", data, 0x1A8)
    width, height = struct.unpack_from(">2H", data, 0x1B4)
    if descriptor == 0x1A200152:
        columns, rows, block_bytes, faces = width // 4, height // 4, 8, 6
    elif descriptor == 0x1A200186:
        columns, rows, block_bytes, faces = width, height, 4, 1
    else:
        raise ValueError(f"Unsupported CAFF texture descriptor: {descriptor:08X}")
    face_size = rows * columns * block_bytes
    if size != face_size * faces or len(data) - size not in (0x2A4, 0x2A8):
        raise ValueError(f"Unexpected GPU payload extent: {path.name}")
    y, x = np.indices((rows, columns), dtype=np.int32)
    offsets = tiled_offset(x, y, columns, block_bytes)
    if offsets.min() != 0 or offsets.max() != face_size - block_bytes:
        raise ValueError(f"Unexpected tiled coordinates: {path.name}")
    raw = np.frombuffer(data, dtype=np.uint8, count=size, offset=len(data) - size)
    linear = raw.reshape(faces, -1, block_bytes)[:, offsets // block_bytes]
    outputs = []
    if block_bytes == 8:
        target = output / f"{path.stem}.dds"
        swapped = linear.reshape(faces, rows, columns, 4, 2)[..., ::-1]
        cube = bytearray(dds(width, height, b"DXT1", swapped.tobytes()))
        struct.pack_into("<I", cube, 20, face_size)
        struct.pack_into("<2I", cube, 108, 0x1008, 0xFE00)
        target.write_bytes(cube)
        with Image.open(target) as image:
            image.load()
        outputs.append(target.name)
    else:
        linear = linear[0]
        target = output / f"{path.stem}_packed.png"
        Image.fromarray(linear[..., ::-1].copy()).save(target)
        outputs.append(target.name)
        # The studio's HDRI shader uses this LogLuv channel arrangement.
        low, high, v, u = np.moveaxis(linear.astype(np.float32), -1, 0)
        y_value = np.exp2((high + low / 255 - 127) / 2)
        z_value = y_value / np.maximum(v / 255, 1 / 255)
        x_value = u / 255 * z_value
        rgb = np.stack((6.0014*x_value - 1.332*y_value + 0.3008*z_value,
                        -2.7008*x_value + 3.1029*y_value - 1.0882*z_value,
                        -1.7996*x_value - 5.7721*y_value + 5.6268*z_value), axis=-1)
        target = output / f"{path.stem}_linear.npy"
        np.save(target, rgb)
        outputs.append(target.name)
        display = np.clip(rgb * 2, 0, 1)
        display = np.where(display <= 0.0031308, display * 12.92,
                           1.055 * display ** (1 / 2.4) - 0.055)
        target = output / f"{path.stem}_preview.png"
        Image.fromarray(np.rint(display * 255).astype(np.uint8)).save(target)
        outputs.append(target.name)
    return {"resource": path.stem, "width": width, "height": height,
            "descriptor": f"0x{descriptor:08X}", "faces": faces, "outputs": outputs}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True)
    source = ROOT / "source/HomeSpace04/bin"
    records = [decode(path, args.output) for path in sorted(source.glob("_0x*.bin"))]
    (args.output / "caff-textures.json").write_text(json.dumps(records, indent=2) + "\n")


if __name__ == "__main__":
    main()
