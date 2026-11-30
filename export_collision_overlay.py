"""Export world-space collision edges from a TrackLoader pack's streamed physics."""
import argparse
from pathlib import Path
import struct

from collision import read_physics
from fh2_world import MiniZip


def export(folder, output):
    edges = set()
    for chunk in sorted(folder.glob("ChunkMap*.dat")):
        archive = MiniZip(folder / chunk.name.replace("ChunkMap", "GeoChunk").replace(".dat", ".minizip"))
        for index, (key,) in enumerate(struct.iter_unpack("<I", chunk.read_bytes())):
            if key >> 24 != 1:
                continue
            mesh = read_physics(archive.read(index))
            for triangle in mesh["triangles"]:
                points = [tuple(mesh["vertices"][i][:3]) for i in triangle[2:5]]
                for i, end in enumerate(points):
                    start = points[i - 1]
                    if start != end:
                        edges.add(tuple(sorted((start, end))))
    if not edges or len(edges) > 2_000_000:
        raise ValueError("Unexpected collision edge count")
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("wb") as out:
        out.write(struct.pack("<4sI", b"TLC1", len(edges)))
        for a, b in sorted(edges):
            out.write(struct.pack("<6f", *a, *b))
    print(output, len(edges))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("track_media", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    export(args.track_media, args.output)
