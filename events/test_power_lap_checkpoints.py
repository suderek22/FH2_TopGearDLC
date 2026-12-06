import math
from pathlib import Path
import tempfile
import unittest
from unittest.mock import MagicMock, patch
import xml.etree.ElementTree as ET

import build_power_lap_route as route


class CheckpointTests(unittest.TestCase):
    def test_widening_and_cp10_alignment(self):
        points = [(100 * math.cos(i * 2 * math.pi / 1434), 0,
                   100 * math.sin(i * 2 * math.pi / 1434)) for i in range(1435)]
        for index, value in {
            645: (-98, 0, 50), 647: (-100, 0, 50), 649: (-102, 0, 50),
            702: (-198, 0, 52), 704: (-200, 0, 52), 706: (-202, 0, 52),
        }.items():
            points[index] = value
        archive = MagicMock()
        archive.__enter__.return_value.read.return_value = b"fixture"
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "route.nt"
            with patch.object(route.zipfile, "ZipFile", return_value=archive), \
                    patch.object(route, "geometry", return_value={"positions": []}), \
                    patch.object(route, "fm5_route_positions", return_value=points):
                route.build(path)
            locators = {
                row.find("Name").get("value"): row.find("SceneTransform").attrib
                for row in ET.parse(path).findall("Locator")
            }

        def position(name):
            return tuple(float(locators[name][f"value._4{i}"]) for i in (1, 2, 3))

        increments = {
            1: (1, 1), 2: (1, 1), 3: (1, 1), 8: (0, 4), 9: (2, 2),
            10: (2, 2), 12: (1, 1), 13: (1, 1), 14: (1, 1),
            17: (2, 2), 18: (2, 2), 20: (2, 0),
        }
        for n, index in enumerate(route.GATES, 1):
            name = f"route_checkpoint_{n - 1:03}"
            center = position(name)
            left, right = route.GATE_EXTENTS.get(index, (7, 7))
            extra_left, extra_right = increments.get(n, (0, 0))
            self.assertAlmostEqual(math.dist(center, position(name + "_left")),
                                   left + extra_left, delta=0.000002, msg=name)
            actual_right = math.dist(center, position(name + "_right"))
            if n == 10:
                self.assertGreaterEqual(actual_right, right + extra_right)
                self.assertAlmostEqual(position(name + "_right")[2],
                                       position("route_checkpoint_010_right")[2], delta=0.000002)
            else:
                self.assertAlmostEqual(actual_right, right + extra_right, delta=0.000002, msg=name)
        finish = "route_checkpoint_020"
        finish_extent = 7 * math.hypot(*route.DIRECTION)
        self.assertAlmostEqual(math.dist(position(finish), position(finish + "_left")), finish_extent, delta=0.000002)
        self.assertAlmostEqual(math.dist(position(finish), position(finish + "_right")), finish_extent, delta=0.000002)


if __name__ == "__main__":
    unittest.main()
