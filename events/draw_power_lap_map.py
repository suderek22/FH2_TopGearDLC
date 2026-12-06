"""Render a top-down checkpoint preview using Dunsfold's packed collision geometry."""
from pathlib import Path
import argparse
import struct
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw, ImageFont

from build_power_lap_route import PROJECT
from collision import read_physics
from fh2_world import MiniZip

HERE = Path(__file__).parent
SIGNUP = (194, 224)


def draw_map(track, background_output=None, route_path=None, output=None):
    chunks = list(track.glob("ChunkMap*.dat"))
    if not chunks:
        raise FileNotFoundError(f"No track collision chunks found in {track}")
    route = {}
    for entry in ET.parse(route_path or HERE / "power-lap/Route5075.nt").findall("Locator"):
        name = entry.find("Name").get("value")
        matrix = entry.find("SceneTransform")
        route[name] = tuple(float(matrix.get(f"value._4{i}")) for i in (1, 3))
    width, height = 1720, 900
    image = Image.new("RGB", (width, height), "#1b2528" if background_output is None else "#262932")
    draw = ImageDraw.Draw(image)
    regular = r"C:\Windows\Fonts\segoeui.ttf"
    bold = r"C:\Windows\Fonts\segoeuib.ttf"

    def project(p):
        return 95 + (p[0] + 750) * 1.37, 151 + (350 - p[1]) * 1.37

    faces = set()
    for path in chunks:
        archive = MiniZip(track / path.name.replace("ChunkMap", "GeoChunk").replace(".dat", ".minizip"))
        for index, (key,) in enumerate(struct.iter_unpack("<I", path.read_bytes())):
            if key >> 24 != 1:
                continue
            physics = read_physics(archive.read(index))
            for triangle in physics["triangles"]:
                if triangle[1] == 55:
                    continue
                vertices = tuple(tuple(round(v, 3) for v in physics["vertices"][i][:3])
                                 for i in triangle[2:5])
                if any(-750 <= x <= 425 and -40 <= z <= 355 for x, _, z in vertices):
                    faces.add((triangle[1], vertices))
    if not faces:
        raise ValueError(f"No Dunsfold collision geometry found in {track}")
    for surface, vertices in sorted(faces, key=lambda row: sum(p[1] for p in row[1])):
        if background_output is None:
            color = "#586267" if surface in (66, 67, 68) else "#32443c"
        else:
            color = "#50545e" if surface in (66, 67, 68) else "#353942"
        draw.polygon([project((x, z)) for x, _, z in vertices], fill=color)

    if background_output is not None:
        image.save(background_output)
        return

    road = [project(p) for name, p in route.items() if name.startswith("route_waypoint_")]
    draw.line(road + road[:1], fill="#0b1518", width=8, joint="curve")
    draw.line(road + road[:1], fill="#51e5d7", width=4, joint="curve")
    label = ImageFont.truetype(bold, 18)
    gate_count = sum(name.startswith("route_checkpoint_") and name[-1].isdigit() for name in route)
    for n in range(gate_count):
        name = f"route_checkpoint_{n:03}"
        point = project(route[name])
        draw.line([project(route[name + "_left"]), project(route[name + "_right"])],
                  fill="#ffca59", width=4)
        dx, dy = {3: (19, 0), 6: (-22, -15), 15: (-13, -17), 16: (17, 15)}.get(
            n + 1, (0, -13 if n % 2 == 0 else 15))
        if n < gate_count - 1:
            draw.text((point[0] + dx, point[1] + dy), str(n + 1),
                      font=label, anchor="mm", fill="#fff3cd", stroke_width=2, stroke_fill="#172023")
    for p, color, name, shift in [(route["finish_line"], "#ffea7d", "START / FINISH", (15, 20)),
                                  (SIGNUP, "#f5a1dd", "SIGN-UP", (-22, -24))]:
        x, y = project(p)
        draw.ellipse((x-7,y-7,x+7,y+7), fill=color, outline="#111918", width=2)
        draw.text((x+shift[0], y+shift[1]), name, font=label, fill=color,
                  stroke_width=2, stroke_fill="#172023")
    draw.rectangle((0, 0, width, 134), fill="#1b2528")
    draw.rectangle((0, 741, width, height), fill="#1b2528")
    draw.text((70, 29), "TOP GEAR POWER LAP", font=ImageFont.truetype(bold, 45), fill="#f3f5ef")
    draw.text((72, 86), "DUNSFOLD AERODROME   /   PROVISIONAL CHECKPOINT PLAN",
              font=ImageFont.truetype(regular, 23), fill="#9ab4b1")
    draw.text((72, 775), f"Drive gates 01 through {gate_count - 1:02} in order, then cross the start / finish gate.",
              font=ImageFont.truetype(regular, 25), fill="#f3f5ef")
    draw.text((72, 819), "Top-down projection of packaged track geometry  /  X increases right, Z increases up",
              font=ImageFont.truetype(regular, 20), fill="#9ab4b1")
    image.save(output or HERE / "power-lap/checkpoint-map.png")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("track", type=Path)
    parser.add_argument("--website-background", type=Path)
    parser.add_argument("--route", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    draw_map(args.track, args.website_background, args.route, args.output)
