"""Prepare isolated registration and texture intermediates for the FM4 studio."""
import argparse
import json
from pathlib import Path
import sqlite3
import struct

ROOT = Path(__file__).resolve().parent
REGISTRATION = """CREATE TEMP TABLE TopGearStudioGuard (ok INTEGER CHECK (ok = 1));
INSERT INTO TopGearStudioGuard VALUES (
    EXISTS (SELECT 1 FROM Tracks WHERE id = 310 AND MediaName = 'HomeSpace04'
            AND EnvironmentId = 39 AND RibbonIndex = 0 AND Active = 0
            AND IsHomespace = 0 AND ContentId = 99 AND MediaTrack = 542)
    AND EXISTS (SELECT 1 FROM Environments WHERE Id = 39 AND MediaName = 'HomeSpace04')
    AND EXISTS (SELECT 1 FROM Tracks WHERE id = 308 AND MediaName = 'HomeSpace02'
                AND IsHomespace = 1 AND ContentId = 0 AND MediaTrack = 542)
);
UPDATE Tracks SET IsHomespace = 1, ContentId = 0 WHERE id = 310;
DROP TABLE TopGearStudioGuard;
"""


def verify_registration(database):
    with sqlite3.connect(database.resolve().as_uri() + "?mode=ro", uri=True) as source:
        with sqlite3.connect(":memory:") as candidate:
            source.backup(candidate)
            before = candidate.execute("SELECT * FROM Tracks ORDER BY id").fetchall()
            candidate.executescript("BEGIN;\n" + REGISTRATION + "COMMIT;")
            after = candidate.execute("SELECT * FROM Tracks ORDER BY id").fetchall()
            changes = [(old[0], {
                col[1]: (a, b)
                for col, a, b in zip(candidate.execute("PRAGMA table_info(Tracks)"), old, new)
                if a != b
            }) for old, new in zip(before, after) if old != new]
            if len(before) != len(after) or changes != [(310, {"IsHomespace": (0, 1), "ContentId": (99, 0)})]:
                raise ValueError(f"Unexpected registration changes: {changes}")


def tiled_offset(x, y, pitch, block_bytes):
    # Xenos 2D tiling in compressed blocks, following Xenia texture_address.h.
    outer = ((y >> 5) * ((pitch + 31) >> 5) + (x >> 5)) << 6
    inner = ((y >> 1) & 7) << 3 | (x & 7)
    offset = (outer | inner) * block_bytes
    bank = (y >> 4) & 1
    pipe = ((x >> 3) & 3) ^ (((y >> 3) & 1) << 1)
    return ((offset >> 8) << 12 | (offset & 224) << 3 | (offset & 16) << 1 | (offset & 15)
            | (y & 1) << 4 | pipe << 6 | bank << 11)


def dds(width, height, fourcc, blocks):
    header = [124, 0x81007, height, width, len(blocks), 0, 0] + [0] * 11
    header += [32, 4, int.from_bytes(fourcc, "little"), 0, 0, 0, 0, 0]
    header += [0x1000, 0, 0, 0, 0]
    return b"DDS " + struct.pack("<31I", *header) + blocks


def export_textures(source, output):
    inventory = []
    for header in sorted(source.glob("*.bix")):
        if header.stem.endswith("_B"):
            continue
        with header.open("rb") as stream:
            magic, width, height, levels, descriptor, total_size, top_size = struct.unpack(">4s6I", stream.read(28))
        payload = header.with_name(header.stem + "_B.bix")
        resident = total_size - top_size
        if magic != b"BIX1" or header.stat().st_size != 28 + resident or payload.stat().st_size != top_size:
            raise ValueError(f"Unexpected BIX pair: {header.name}")
        record = {"resource": header.stem, "width": width, "height": height,
                  "mip_count": levels, "descriptor": f"0x{descriptor:08X}",
                  "resident_bytes": resident, "top_mip_bytes": top_size}
        inventory.append(record)
        formats = {0x1A207F54: (b"DXT5", 16), 0x1A207F7B: (b"ATI1", 8),
                   0x1A200171: (b"ATI2", 16)}
        if descriptor not in formats:
            raise ValueError(f"Unsupported BIX descriptor: {descriptor:08X}")
        fourcc, block_bytes = formats[descriptor]
        raw = payload.read_bytes()
        swapped = bytearray(len(raw))
        swapped[::2], swapped[1::2] = raw[1::2], raw[::2]
        columns, rows = width // 4, height // 4
        if len(swapped) != columns * rows * block_bytes:
            raise ValueError(f"Unexpected top mip size: {payload.name}")
        linear = bytearray()
        for y in range(rows):
            for x in range(columns):
                offset = tiled_offset(x, y, columns, block_bytes)
                linear.extend(swapped[offset:offset + block_bytes])
        if len(linear) != len(swapped):
            raise ValueError(f"Invalid tiled address for {payload.name}")
        target = header.stem + ".dds"
        (output / target).write_bytes(dds(width, height, fourcc, linear))
        record.update({"intermediate": target, "fourcc": fourcc.decode("ascii"),
                       "exported_mip_count": 1})
    return inventory


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database", type=Path, help="FH2 native database to validate read-only")
    parser.add_argument("output", type=Path, help="New directory for intermediate files")
    args = parser.parse_args()
    verify_registration(args.database)
    args.output.mkdir(parents=True)
    inventory = export_textures(ROOT / "source/HomeSpace04/bin", args.output)
    (args.output / "registration.sql").write_text(REGISTRATION, encoding="utf-8")
    (args.output / "textures.json").write_text(json.dumps(inventory, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
