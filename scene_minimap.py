"""Build short connected NAVW roads to bound FH2's per-road map simplification."""

import math
import struct

from openworld_navigation import NAV_WIDTHS, closed_road


def minimap_route(points, stamp, segment_length=12, road_type="b"):
    world = closed_road(points, stamp, road_type)
    count = len(points)
    sections = []
    start = 0
    length = 0.0
    for end in range(1, count + 1):
        length += math.dist(points[end - 1], points[end % count])
        if length >= segment_length or end == count:
            sections.append([i % count for i in range(start, end + 1)])
            start, length = end, 0.0

    tables = [bytes.fromhex(row["data"]) for row in world["tables"]]
    properties = world["counts"][4]
    node_roads = [[] for _ in points]
    roads, references, incidences, nodes = (bytearray() for _ in range(4))
    for road_id, section in enumerate(sections):
        roads.extend(struct.pack("<2q2I", len(references) // 8, 0, len(section), properties))
        for offset, node in enumerate(section):
            references.extend(struct.pack("<q", node))
            node_roads[node].append((road_id, offset))
    for i, links in enumerate(node_roads):
        nodes.extend(struct.pack("<2qI3f2I", len(incidences) // 16, -1, i, *points[i],
                                 len(links), 0))
        for road_id, offset in links:
            incidences.extend(struct.pack("<qII", road_id, offset, 0))
    tables[:4] = [nodes, roads, references, incidences]
    counts = [len(row) // width for row, width in zip(tables, NAV_WIDTHS)]
    header = bytearray.fromhex(world["header"])
    struct.pack_into("<9i", header, 72, *counts)
    result = dict(world, counts=counts, header=header.hex(),
                  tables=[dict(data=row.hex(), padding=bytes(-len(row) % 16).hex()) for row in tables])
    validate_minimap_route(result, points)
    return result


def validate_minimap_route(world, points):
    nodes, roads, refs, incidences = [bytes.fromhex(row["data"]) for row in world["tables"][:4]]
    chain, reverse = [], set()
    for i, (start, _, count, _) in enumerate(struct.iter_unpack("<2q2I", roads)):
        section = struct.unpack_from(f"<{count}q", refs, start * 8)
        if len(section) < 2 or (chain and chain[-1] != section[0]):
            raise ValueError("Minimap road segments do not meet")
        chain.extend(section[1:] if chain else section)
        reverse.update((node, i, offset) for offset, node in enumerate(section))
    if chain != [*range(len(points)), 0]:
        raise ValueError("Minimap segments differ from the source route")
    for i, (start, _, node, x, y, z, count, _) in enumerate(struct.iter_unpack("<2qI3f2I", nodes)):
        if node != i or (x, y, z) != struct.unpack("<3f", struct.pack("<3f", *points[i])):
            raise ValueError("Minimap node does not match the source")
        for off in range(start, start + count):
            road, index, _ = struct.unpack_from("<qII", incidences, off * 16)
            reverse.remove((node, road, index))
    if reverse:
        raise ValueError("Minimap road incidence lists are incomplete")
