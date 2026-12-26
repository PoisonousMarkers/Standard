"""Ground contact in the Long Flats modeller."""
import unittest
from unittest.mock import patch

import numpy as np
import flats


class GroundTest(unittest.TestCase):
    def test_twisted_cell(self):
        h = np.zeros((flats.N, flats.N))
        mid = flats.N // 2
        h[mid:mid + 2, mid:mid + 2] = [[10, 20], [30, 60]]
        h[-1, -1] = 4
        with patch.object(flats, "land", return_value={"h": h}):
            self.assertEqual(flats.G(.5 * flats.STEP, .5 * flats.STEP), 35)
            x = np.array([.25, .75]) * flats.STEP
            np.testing.assert_allclose(flats.height(x, x[::-1]), [32.5, 27.5])
            self.assertEqual(flats.G(500, 500), 4)
