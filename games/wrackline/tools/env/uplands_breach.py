"""West Culvert. Local +Z leads out of the enclosure, through the lifting screen."""
X, Y, Z, YAW = -200, 4, 56, -90


def layout(s):
    s.exit("Breach", "West Culvert", X, Z, y=Y, yaw=YAW, board=(X + 1.25, Y, Z))
    # The screen stays solid in simulation. Only the leaving animation goes through.
    s.turn("grille", "thin", X, Z, 2, .16, 1.65, YAW, Y, draw=False)
    s.turn("header", "concrete", X, Z, 2, 1.44, 4.95, YAW, Y + 1.65, draw=False)
    s.turn("roof", "concrete", X - 2.46, Z, 3, 3.48, .5, YAW, Y + 1.65, draw=False)
    for side in (-1, 1):
        s.turn("pier", "concrete", X, Z + 2 * side, 2, 1.44, 7, YAW, Y - .4, draw=False)
        s.turn("drain", "concrete", X - 2.46, Z + 1.25 * side, .5, 3.48, 2.05, YAW, Y - .4, draw=False)


def draw(s, m):
    m.push(X, Y, Z, YAW)
    # Keep the throat clear for the handle as well as the bars, up to full travel.
    m.box((-1, 1.65, .11), (1, 3.36, .72), .035, "cast", skip="")
    m.box((-1, 1.65, -.72), (1, 3.36, -.27), .035, "cast", skip="")
    m.box((-1, 3.36, -.72), (1, 6.6, .72), .03, "cast", skip="")
    m.box((-1.5, 1.65, .72), (1.5, 2.15, 4.2), .04, "cast", skip="")
    m.box((-3.07, 6.45, -.83), (3.07, 6.7, .83), .04, "steel", skip="")
    for h in (7.08, 7.41):
        m.tube([(-3, h, 0), (0, h - .1, 0), (3, h, 0)], .021, 5, "steel")
    m.tube([(-3, 6.6, 0), (-3, 7.5, 0)], .058, 6, "steel")
    m.box((-1.43, -.09, -2.45), (1.43, .009, 4.2), .02, "cast")
    for side in (-1, 1):
        m.box((side, -.4, -.72), (3 * side, 6.6, .72), .055, "concrete", base=0)
        m.box((side, -.4, .72), (1.5 * side, 1.65, 4.2), .025, "concrete", base=0)
        # Retaining channels capture the screen edges between two steel lips.
        for z in (-.14, .07):
            m.box((.895 * side, -.05, z), (1.03 * side, 1.69, z + .07), .012, "steel")
        m.box((.957 * side, 0, -.07), (1.02 * side, 1.65, .07), 0, "seal")
        m.box((1.01 * side, -.04, -.82), (1.26 * side, 1.89, -.69), .02, "steel")
        for h in (.13, .84, 1.55):
            m.lathe((1.14 * side, h, -.82), "z", [(-.027, 0), (-.027, .038), (0, .038)], 6)
        # Paired silt traps along the apron leave a dry strip for boots.
        m.box((.76 * side, .009, -2.33), (1.18 * side, .02, -.83), 0, "seal")
        for i in range(15):
            z = -2.3 + .097 * i
            m.box((.76 * side, .02, z), (1.18 * side, .038, z + .042), 0, "steel")
        # Inspection ports with recessed centres, heavy cast rims and retaining studs.
        a = 2.13 * side
        m.lathe((a, 1.1, -.72), "z", [(-.105, 0), (-.105, .51), (.01, .51)], 16, "seal")
        m.lathe((a, 1.1, -.72), "z", [(0, .39), (-.17, .39), (-.17, .56), (0, .56)], 16)
        for u, v in ((.47, 0), (-.47, 0), (0, .47), (0, -.47)):
            m.lathe((a + u, 1.1 + v, -.89), "z", [(-.04, 0), (-.04, .041), (0, .041)], 6)
        m.tube([(a - .19, 1.1, -.8), (a - .19, 1.1, -.96),
                (a + .19, 1.1, -.96), (a + .19, 1.1, -.8)], .032, 8, "steel")
    # Bypass pipe with two flange joints above the removable screen housing.
    m.tube([(-2.6, 3.7, -.67), (-2.6, 3.7, -.9), (-2.42, 3.7, -1.08),
            (2.42, 3.7, -1.08), (2.6, 3.7, -.9), (2.6, 3.7, -.67)], .15, 12, "steel")
    for x in (-1.32, 1.32):
        m.lathe((x, 3.7, -1.08), "x", [(-.06, .15), (-.06, .235), (.06, .235), (.06, .15)], 14)
    m.box((-1.38, 1.65, -.97), (1.38, 1.86, -.69), .025, "steel", skip="")
    m.box((-.92, 1.91, -.76), (.92, 3.18, -.71), .022, "seal", skip="")
    for h in (2.06, 2.5):
        m.tube([(-.62, h + .35, -.8), (0, h, -.8), (.62, h + .35, -.8)], .091, 8, "blue")
    m.pop()
