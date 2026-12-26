"""Geometry checks for the inland sites on the Long Flats."""
from collections import Counter
import unittest
from unittest.mock import patch

import numpy as np

import cable_halls
import causeway
from inland_lights import hang_lights
from kit import Mesh
import ponds
import pumphouse


def vertices(mesh, material):
    return np.vstack([p for (_, _, name, near), (positions, _, _, _) in mesh.parts.items()
                      if name == material and not near for p in positions])


class InlandTest(unittest.TestCase):
    def test_ceiling_lights_hang_from_the_roof_in_each_hall(self):
        for module, x, y, z, roof in ((cable_halls, -33.3, 5.5, -25, 10),
                                      (cable_halls, 29, 7.9, -14, 10),
                                      (pumphouse, 8.6, 8.4, -6.4, 10),
                                      (ponds, -57.5, 6.9, 24, 8)):
            with self.subTest(site=module.__name__, x=x), patch.object(pumphouse.K, "NEW", [False]):
                mesh = Mesh()
                hang_lights(module.layout(), mesh)
                steel = vertices(mesh, "steel")
                for u in (x - .5, x + .5):
                    rod = steel[(abs(steel[:, 0] - u) < .03) & (abs(steel[:, 2] - z) < .03)]
                    self.assertLess(rod[:, 1].min(), y + .12)
                    self.assertGreater(rod[:, 1].max(), roof)

    def test_refuge_light_is_fastened_to_the_deck(self):
        mesh = Mesh()
        causeway.refuge_lamp_mount(mesh)
        steel = vertices(mesh, "steel")
        self.assertLess(steel[:, 1].min(), 2.46)
        self.assertGreater(steel[:, 1].max(), 3.1)
        self.assertGreater(steel[steel[:, 1] < 2.7, 2].max(), 6.08)

    def test_rack_stock_is_closed_and_reaches_both_bearers(self):
        for length in (2, 4):
            mesh = Mesh()
            cable_halls.hall_rack(mesh, np.array([-.5, 0, -length / 2]),
                                  np.array([.5, 2.4, length / 2]), {"along": "z"})
            steel = vertices(mesh, "steel")
            for y in (.42, .92, 1.42, 1.92):
                shelf = steel[np.isclose(steel[:, 1], y)]
                self.assertLess(shelf[:, 2].min(), -length / 2 + .08)
                self.assertGreater(shelf[:, 2].max(), length / 2 - .08)
            # Weld the seams and count both sides of every edge, including the cut ends.
            edges = Counter()
            for (_, _, name, near), (points, normals, _, indices) in mesh.parts.items():
                if name != "cable" or near:
                    continue
                faces = np.concatenate(indices).reshape(-1, 3)
                for face, n in zip(np.vstack(points)[faces], np.vstack(normals)[faces]):
                    self.assertGreater(np.cross(face[1] - face[0], face[2] - face[0]) @ n.mean(0), 0)
                    v = list(map(tuple, np.round(face, 6)))
                    edges.update(tuple(sorted((v[i - 1], v[i]))) for i in range(3))
            self.assertEqual(set(edges.values()), {2})
            stock = vertices(mesh, "cable")
            self.assertTrue(np.all(abs(stock[:, 2]) >= length / 2 - .08))
            self.assertTrue(np.all(abs(stock[:, 2]) < length / 2))
            self.assertTrue(np.all(abs(stock[:, 0]) < .4))
            for sign in (-1, 1):
                end = stock[stock[:, 2] * sign > 0]
                for y in (.42, .92, 1.42, 1.92):
                    layer = end[(end[:, 1] >= y - .001) & (end[:, 1] < y + .4)]
                    if len(layer):
                        self.assertAlmostEqual(layer[:, 1].min(), y)

    def test_gallery_bearings_bridge_the_posts_and_deck(self):
        mesh = Mesh()
        with patch.object(pumphouse.K, "NEW", [False]):
            site = pumphouse.layout()
        pumphouse.gallery_bearings(mesh, site.solids)
        steel = vertices(mesh, "steel")
        for x in (-1.4, 6.4, 13.2):
            seat = steel[abs(steel[:, 0] - x) < .45]
            self.assertLess(seat[:, 1].min(), 3.28)
            self.assertGreater(seat[:, 1].max(), 3.52)
            self.assertLess(seat[:, 1].max(), 3.6)

    def test_hut_ladder_is_braced_to_the_shaft_below_the_rim(self):
        mesh = Mesh()
        ponds.hut_ladder(mesh)
        steel = vertices(mesh, "steel")
        for x in (49.78, 50.22):
            foot = steel[(abs(steel[:, 0] - x) < .08) & (abs(steel[:, 1] - 4.8) < .13)]
            self.assertLess(foot[:, 2].min(), 1.4)
            self.assertGreater(foot[:, 2].max(), 1.89)

    def test_refuge_line_has_a_mount_on_each_wall(self):
        mesh = Mesh()
        causeway.refuge_laundry(mesh)
        steel = vertices(mesh, "steel")
        for axis, point in ((0, (-32.75, 6.05, 6.9)), (2, (-30.6, 6.05, 5.45))):
            mount = steel[np.linalg.norm(steel - point, axis=1) < .1]
            self.assertLess(mount[:, axis].min(), point[axis] - .05)
            self.assertGreater(mount[:, axis].max(), point[axis])


if __name__ == "__main__":
    unittest.main()
