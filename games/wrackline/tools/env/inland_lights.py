"""Suspension for the strip lights in the inland halls."""


def hang_lights(site, mesh):
    roofs = [s for s in site.solids if s["kind"] == "roof"]
    for lamp in site.lamps:
        x, y, z = lamp["at"]
        if lamp["mount"] != "ceiling" or y < 0:
            continue
        # Fit the pair to a single slab. Leave open shafts and broken bays alone.
        roof = min((s["lo"][1] for s in roofs if s["lo"][1] > y
                    and s["lo"][0] <= x - .5 and x + .5 <= s["hi"][0]
                    and s["lo"][2] <= z <= s["hi"][2]), default=None)
        if roof is None or roof <= y + .12:
            continue
        # The standard casing omits its top where it normally meets concrete.
        mesh.face([(x + dx, y + .12, z + dz) for dx, dz in
                   ((-.7, -.1), (.7, -.1), (.7, .1), (-.7, .1))], (0, 1, 0), "steel")
        for u in (x - .5, x + .5):
            mesh.tube([(u, y + .11, z), (u, roof + .025, z)], .022, 5, "steel")
