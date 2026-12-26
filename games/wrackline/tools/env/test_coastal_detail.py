"""Geometry checks for the Cable Halls blocks and Causeway refuge."""
import unittest
from unittest.mock import patch

import numpy as np

import cable_halls
import causeway
from kit import Mesh


def triangles(mesh, material):
    for (_, _, name, near), (positions, normals, _, indices) in mesh.parts.items():
        if name != material or near:
            continue
        i = np.concatenate(indices).reshape(-1, 3)
        yield np.vstack(positions)[i], np.vstack(normals)[i]


class CoastalDetailTest(unittest.TestCase):
    def test_tug_belts_reach_the_ground_and_keep_their_profile_at_distance(self):
        mesh = Mesh()
        causeway.tug_track(mesh, 1, 2.3)
        self.assertEqual(len(mesh.stack), 1)
        shell = np.vstack([p.reshape(-1, 3) for p, _ in triangles(mesh, "frame")])
        self.assertLess(shell[:, 1].min(), .1)
        self.assertGreater(shell[:, 1].max(), 1.1)
        self.assertGreater(shell[:, 2].max(), 2.19)
        self.assertLess(shell[:, 2].min(), -2.19)
        shoes = np.vstack([np.vstack(pos) for (_, _, mat, near), (pos, _, _, _) in mesh.parts.items()
                           if near and mat == "steel"])
        self.assertAlmostEqual(shoes[:, 1].min(), 0)
        self.assertGreater(shoes[:, 1].max(), 1.19)
        for d in (-1, 1):
            self.assertGreater((d * shoes[:, 2]).max(), 2.25)

    def test_tug_fits_the_original_cover_in_both_orientations(self):
        for along, size in (("z", [3., 2.6, 4.6]), ("x", [4.6, 2.6, 3.])):
            mesh = Mesh()
            with patch.object(causeway.D, "fringe"), patch.object(mesh, "heap"):
                causeway.tug(mesh, np.zeros(3), np.array(size), {"along": along})
            self.assertEqual(len(mesh.stack), 1)
            vertices = np.vstack([np.vstack(pos) for pos, _, _, _ in mesh.parts.values()])
            self.assertTrue(np.all(vertices >= -.001), vertices.min(axis=0))
            self.assertTrue(np.all(vertices <= np.array(size) + .001), vertices.max(axis=0))
            self.assertAlmostEqual(vertices[:, 1].min(), 0)
            self.assertGreater(vertices[:, 1].max(), 2.55)

    def test_sleeves_face_into_the_holes_and_run_into_the_backing(self):
        mesh = Mesh()
        cable_halls.duct_stack(mesh, [-2, 0, -.4], [2, 2.5, .4], {})
        ends = {-1: set(), 1: set()}
        for p, normals in triangles(mesh, "iron"):
            # A sleeve runs in from the front or back. The straps sit outside.
            z = abs(p[:, :, 2])
            sleeve = (z.min(axis=1) < .14) & (z.max(axis=1) > .30) & (z.max(axis=1) < .34)
            for face, n in zip(p[sleeve], normals[sleeve]):
                axis = face.mean(axis=0)
                inward = np.cross(face[1] - face[0], face[2] - face[0])
                self.assertGreater(inward @ n.mean(axis=0), 0)
                centre = (face[:, :2] + .118 * n[:, :2]).mean(axis=0)
                self.assertGreater(inward[:2] @ (centre - axis[:2]), 0)
                ends[np.sign(axis[2])].add(tuple(np.round(centre, 4)))
        self.assertEqual(len(ends[1]), 32)
        self.assertEqual(ends[1], ends[-1])

    def test_piers_have_a_foot_in_the_mud_and_steel_at_the_deck(self):
        mesh = Mesh()
        causeway.refuge_piers(mesh)
        for material, y in (("cast_low", -.15), ("steel", 3.1)):
            vertices = np.vstack([p.reshape(-1, 3) for p, _ in triangles(mesh, material)])
            for x in (-32.6, -27.4):
                for z in (5.6, 11.4):
                    pier = vertices[(abs(vertices[:, 0] - x) < .7) & (abs(vertices[:, 2] - z) < .7)]
                    self.assertLess(pier[:, 1].min(), y)
                    self.assertGreater(pier[:, 1].max(), y)


if __name__ == "__main__":
    unittest.main()
