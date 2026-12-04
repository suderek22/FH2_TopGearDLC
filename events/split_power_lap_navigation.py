"""Split Dunsfold's route into short connected sat-nav roads."""
import struct

from openworld_navigation import NAV_WIDTHS, read_navw, write_navw


def split_navigation(data):
    world = read_navw(data)
    tables = [bytes.fromhex(table["data"]) for table in world["tables"]]
    count, _, _, _, property_count, *_ = world["counts"]
    original = list(struct.iter_unpack("<q", tables[2]))
    original = [row[0] for row in original]
    assert all(offset == 0 and length == property_count for _, offset, _, length
               in struct.iter_unpack("<2q2I", tables[1]))
    traversed = [node for node, next_node in zip(original, original[1:]) if node != next_node]
    assert traversed == list(range(count)) and original[-1] == 0
    # Keep every original point, with decision nodes at most two edges apart.
    roads = [list(range(start, min(start + 2, count))) +
             [min(start + 2, count) % count] for start in range(0, count, 2)]
    incidences = [[] for _ in range(count)]
    road_rows = bytearray()
    references = bytearray()
    for road, nodes in enumerate(roads):
        road_rows.extend(struct.pack("<2q2I", len(references) // 8,
                                     0, len(nodes), property_count))
        for offset, node in enumerate(nodes):
            incidences[node].append((road, offset))
            references.extend(struct.pack("<q", node))
    node_rows = bytearray(tables[0])
    incidence_rows = bytearray()
    for node, links in enumerate(incidences):
        assert len(links) in (1, 2)
        struct.pack_into("<q", node_rows, node * 40, len(incidence_rows) // 16)
        struct.pack_into("<I", node_rows, node * 40 + 32, len(links))
        for road, offset in links:
            incidence_rows.extend(struct.pack("<qII", road, offset, 0))
    tables[:4] = [node_rows, road_rows, references, incidence_rows]
    counts = [len(row) // width for row, width in zip(tables, NAV_WIDTHS)]
    header = bytearray.fromhex(world["header"])
    struct.pack_into("<9i", header, 72, *counts)
    world.update(counts=counts, header=header.hex(), tables=[
        {"data": row.hex(), "padding": bytes((-len(row)) % 16).hex()} for row in tables])
    result = write_navw(world)
    assert read_navw(result)["counts"] == counts
    return result
