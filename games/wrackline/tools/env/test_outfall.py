"""Run with python tools/env/test_outfall.py from games/wrackline."""
import unittest
from unittest.mock import patch

import numpy as np

import outfall
from kit import Mesh


class OutfallTest(unittest.TestCase):
    def setUp(self):
        self.mesh = Mesh()
        self.mesh.ground_at = lambda x, z: (0, "floor")
        outfall.cast_floors(self.mesh)

    def test_basin_ramps_meet_the_floor(self):
        for z, y in ((-27, 0), (-24, -.45), (-21, -.9), (-4, -.9), (-1, -.45), (2, 0)):
            self.assertAlmostEqual(self.mesh.ground_at(0, z)[0], y)

    def test_broken_concrete_follows_the_ramp_onto_the_apron(self):
        with patch.object(self.mesh, "lump") as lump, patch.object(self.mesh, "bits") as bits:
            outfall.ramp_rubble(self.mesh)
        self.assertEqual(lump.call_count, 10)
        self.assertEqual(bits.call_count, 5)
        for call in lump.call_args_list:
            x, y, z = call.args[:3]
            self.assertAlmostEqual(y, .15 * (z - 2) + .012 if z <= 2 else 0)
        for call in bits.call_args_list:
            # Each crumb has a raised centre and four feet, slightly irregular.
            feet = call.args[0][1:]
            ground = np.where(feet[:, 2] <= 2, .15 * (feet[:, 2] - 2) + .012, 0)
            np.testing.assert_allclose(feet[:, 1], ground, atol=.045)

    def test_tunnel_plank_touches_the_cast_plates_at_both_ends(self):
        outfall.tunnel_wood(self.mesh, -3.4, 15.8)
        rotation, origin = self.mesh.stack[-1]
        for end in (-.9, .9):
            x, y, z = origin + rotation @ [end * .5, 0, -end * np.sin(np.radians(60))]
            self.assertAlmostEqual(y, -.9 * (z - 10) / 7 + .012)


if __name__ == "__main__":
    unittest.main()
