"""Build the draft native locator file for Top Gear Power Lap."""
import argparse
import math
from pathlib import Path
import sys
import xml.etree.ElementTree as ET
import zipfile

PROJECT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT))
from navigation import geometry
from openworld_navigation import fm5_route_positions

SPAWN = (283.592712, 0.381009579, 195.880096)
DIRECTION = (-0.998773813, 0.0496612005)
GATES = (96, 261, 296, 324, 375, 420, 449, 486, 540, 647, 704,
         758, 792, 949, 1019, 1104, 1148, 1308, 1349, 1418)
# Distances from the racing line to the measured runway edges, inset 0.25-0.34 m.
GATE_EXTENTS = {540: (35.2, 9.3), 647: (39.1, 5.4),
                1148: (32.5, 12.0), 1308: (32.5, 12.3)}
GATE_WIDENING = {
    1: (1, 1), 2: (1, 1), 3: (1, 1),
    8: (0, 4), 9: (2, 2), 10: (2, 2),
    12: (1, 1), 13: (1, 1), 14: (1, 1),
    17: (2, 2), 18: (2, 2), 20: (2, 0),
}


def locator(root, name, point, heading):
    fx, fz = heading
    length = math.hypot(fx, fz)
    fx, fz = fx / length, fz / length
    matrix = ((fz, 0, -fx, 0), (0, 1, 0, 0), (fx, 0, fz, 0), (*point, 1))
    row = ET.SubElement(root, "Locator", Version="2")
    ET.SubElement(row, "Name", value=name)
    ET.SubElement(row, "GUID", value="0")
    ET.SubElement(row, "SceneTransform", {
        f"value._{i}{j}": f"{value:.6f}" for i, vector in enumerate(matrix, 1)
        for j, value in enumerate(vector, 1)})
    ET.SubElement(row, "AttachTo")


def build(output=None):
    with zipfile.ZipFile(PROJECT / "source/topgear/ribbon_00/AI.zip") as archive:
        points = fm5_route_positions(geometry(archive.read("Track.geo"))["positions"])
    if len(points) != 1435 or math.dist(points[-1], points[0]) > 3:
        raise ValueError("Unexpected Dunsfold circuit")
    root = ET.Element("TrackLocators")

    def heading(i):
        a, b = points[(i - 2) % len(points)], points[(i + 2) % len(points)]
        x, z = b[0] - a[0], b[2] - a[2]
        length = math.hypot(x, z)
        return x / length, z / length

    cp11_index = GATES[10]
    cp11_fx, _ = heading(cp11_index)
    cp11_right = GATE_EXTENTS.get(cp11_index, (7, 7))[1] + GATE_WIDENING.get(11, (0, 0))[1]
    cp11_right_z = points[cp11_index][2] - cp11_right * cp11_fx

    locator(root, "route_waypoint_000", (SPAWN[0], -0.102, SPAWN[2]), DIRECTION)
    for waypoint, i in enumerate(range(8, len(points) - 4, 8), 1):
        locator(root, f"route_waypoint_{waypoint:03}", points[i], heading(i))
    for n, i in enumerate(GATES):
        x, y, z = points[i]
        fx, fz = heading(i)
        name = f"route_checkpoint_{n:03}"
        left, right = GATE_EXTENTS.get(i, (7, 7))
        extra_left, extra_right = GATE_WIDENING.get(n + 1, (0, 0))
        left += extra_left
        right += extra_right
        if n == 9:
            # Match CP11's flare across the runway (world Z), not its distant longitudinal position.
            if abs(fx) < 1e-6:
                raise ValueError("Checkpoint 10 cannot be aligned to checkpoint 11 in world Z")
            aligned_right = (z - cp11_right_z) / fx
            if aligned_right < right:
                raise ValueError("Checkpoint 11 alignment would narrow checkpoint 10")
            right = aligned_right
        locator(root, name, (x, y, z), (fx, fz))
        locator(root, name + "_left", (x - left * fz, y, z + left * fx), (fx, fz))
        locator(root, name + "_right", (x + right * fz, y, z - right * fx), (fx, fz))
    # FH2 ends the lap at the last ordered gate. Keep the course gates
    # and add a final gate aligned with the painted start/finish.
    x, _, z = SPAWN
    y = -0.102
    fx, fz = DIRECTION
    finish_gate = f"route_checkpoint_{len(GATES):03}"
    locator(root, finish_gate, (x, y, z), DIRECTION)
    locator(root, finish_gate + "_left", (x - 7 * fz, y, z + 7 * fx), DIRECTION)
    locator(root, finish_gate + "_right", (x + 7 * fz, y, z - 7 * fx), DIRECTION)
    locator(root, f"route_waypoint_{waypoint + 1:03}", (x, y, z), DIRECTION)
    for slot in range(12):
        behind = 3.5 + (slot // 2) * 9
        lateral = -1.65 if slot % 2 == 0 else 1.65
        grid = (x - behind * fx + lateral * fz, SPAWN[1],
                z - behind * fz - lateral * fx)
        locator(root, f"start_location_{slot:03}", grid, DIRECTION)
    parking = (x + 25 * fx, y, z + 25 * fz)
    locator(root, "end_position_000", parking, (-fx, -fz))
    locator(root, "finish_line", (SPAWN[0], -0.102, SPAWN[2]), DIRECTION)
    ET.indent(root, space="  ")
    if output is None:
        output = Path(__file__).with_name("power-lap") / "Route5075.nt"
    output.parent.mkdir(parents=True, exist_ok=True)
    ET.ElementTree(root).write(output, encoding="utf-8", xml_declaration=True)
    parsed = ET.parse(output)
    names = [entry.attrib["value"] for entry in parsed.findall("./Locator/Name")]
    assert len(names) == len(set(names)) and names.count("finish_line") == 1
    assert [name for name in names if name.startswith("start_location_")] == [f"start_location_{slot:03}" for slot in range(12)]
    assert sum(name.startswith("route_checkpoint_") for name in names) == (len(GATES) + 1) * 3
    print(f"{len(GATES)} course gates and finish gate, 12 grid positions, {len(names)} locators")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    build(parser.parse_args().output)
