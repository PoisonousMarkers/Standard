"""Run from tools/env with python -m unittest test_uplands_landscape."""
import unittest

import numpy as np
from scipy.ndimage import map_coordinates

import uplands
import uplands_surfaces
import uplands_wood
import uplands_landscape as landscape
from kit import Mesh
from place import Site


class LandscapeTest(unittest.TestCase):
    def test_fir_coverage(self):
        material = Mesh().look(uplands_wood.PINE, lambda uri: uri)
        self.assertEqual(material["alphaMode"], "MASK")
        self.assertEqual(material["pbrMetallicRoughness"]["baseColorTexture"], "uplands_pine_cutout.png")
        coverage = uplands_surfaces.fir_spray() / 255
        # At the last mip the whole shoot becomes one sample. Keep that
        # sample alive, but leave negative space between the side shoots.
        self.assertGreater(coverage.mean(), material["alphaCutoff"])
        self.assertLess(coverage.mean(), .8)
        self.assertTrue(coverage[256, :500].all())
        self.assertFalse(coverage[:, -1].any())

    def test_lanes_and_approaches_remain_clear(self):
        land = uplands.land()
        for b in landscape.blocks():
            x, z = b.samples()
            ij = (np.array([z, x]) + uplands.HALF) / uplands.STEP
            for name, radius in (("road", 3.5), ("trail", 1.6), ("away", 1.)):
                with self.subTest(x=b.x, z=b.z, lane=name):
                    distance = map_coordinates(land[name], ij, order=1)
                    self.assertGreater(distance.min(), radius)

    def test_plant_clearance_matches_collision(self):
        site = Site("uplands", "Uplands", 0, -450, 450, -450, 450, own_ground=False)
        landscape.populate(site, uplands.height)
        self.assertEqual(len(site.turned), len(landscape.blocks()))
        for solid, b in zip(site.turned, landscape.blocks()):
            self.assertEqual(solid["size"][::2], (b.width, b.depth))
            self.assertEqual(solid["yaw"], b.yaw)
            self.assertLess(solid["at"][1], uplands.height(*b.samples()).min())
        centers = np.array([(b.x, b.z) for b in landscape.blocks()])
        self.assertTrue((landscape.margin(*centers.T) < 0).all())
        for _, x, z, _ in uplands.GATES:
            self.assertGreater(landscape.margin(x, z), 10)

    def test_stones_have_closed_faces_and_unit_normals(self):
        mesh = Mesh()
        rng = np.random.default_rng(631)
        for wall in (True, False):
            landscape.slab(mesh, rng, 0, 1, .9, 0, 1, wall)
        for positions, normals, uv, indices in mesh.parts.values():
            for p, n, t, i in zip(positions, normals, uv, indices):
                self.assertTrue(np.isfinite(t).all())
                np.testing.assert_allclose(np.linalg.norm(n, axis=1), 1.)
                triangles = p[(i - i.min()).reshape(-1, 3)]
                edges = np.stack((triangles, np.roll(triangles, -1, axis=1)), axis=2).reshape(-1, 2, 3)
                forward = {(tuple(a), tuple(b)) for a, b in edges}
                self.assertEqual(len(forward), len(edges))
                self.assertEqual(forward, {(b, a) for a, b in forward})
