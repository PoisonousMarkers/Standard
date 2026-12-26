"""World-space terrain features in metres. Positive Z points south."""
import numpy as np


def relief(x, z, wind, gullies):
    # Fold the long ridges gently in plan so the runout of a spur curves around its hollow.
    u, v = x + 3.3 * wind, z + 2.6 * gullies

    def bank(px, pz, width, length, skew):
        along = v - pz
        return np.exp(-((u - px - along * skew) / width)**2 - (along / length)**2)

    hills = (3.1 * bank(2, 12, 52, 65, .12)
             + 6.4 * bank(-58, 52, 24, 47, -.58)
             + 5.8 * bank(52, 83, 25, 44, .49)
             + 4.2 * bank(-53, 151, 31, 28, .72)
             + 4.6 * bank(74, 158, 44, 24, -.75)
             + 6.8 * bank(40, -35, 24, 52, -.28)
             + 4.6 * bank(-31, -84, 23, 45, .24)
             + 5.5 * bank(-149, 27, 25, 49, .33)
             + 5.9 * bank(151, 17, 27, 51, -.53)
             + 5.6 * bank(-97, -156, 55, 32, -.7)
             + 6.1 * bank(116, -154, 52, 31, .64)
             + 3.7 * bank(18, -193, 64, 22, -.5))
    # Dry swales are shallow enough to cross anywhere. Their bends interrupt fire down the valley.
    cut = np.exp(-((u - 15 - 13 * np.sin(v / 19)) / 11)**2 - ((v - 79) / 57)**2)
    drainage = (2.45 * cut + 2.55 * bank(-90, 43, 13, 47, .32)
                + 2.15 * bank(107, 30, 15, 45, -.38)
                + 2.65 * bank(1, -79, 19, 42, -.36)
                + 1.95 * bank(-20, 114, 20, 35, -.52))
    glade = np.hypot((x + 3 - .25 * z) / 43, (z - 23) / 55)
    return hills, drainage, glade
