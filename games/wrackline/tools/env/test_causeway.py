"""Run with python tools/env/test_causeway.py from games/wrackline."""
import unittest
from unittest.mock import patch

import causeway
from kit import Mesh
from place import Site


class CausewayTest(unittest.TestCase):
    def test_wrack_stays_on_the_yard(self):
        site = Site("yard", "Yard", 5, -4, 4, -3, 3)
        site.cut(-4, 4, -1, 1, -1.6)
        mesh = Mesh()
        with patch.object(mesh, "_tuft") as tuft:
            causeway.strewn(site, mesh, -4, 4, -3, 3, 200, stones=0)
        self.assertGreater(tuft.call_count, 0)
        for call in tuft.call_args_list:
            x, _, z, *_ = call.args
            self.assertLessEqual(abs(x), 4)
            self.assertLessEqual(abs(z), 3)
            self.assertGreaterEqual(abs(z), 1)


if __name__ == "__main__":
    unittest.main()
