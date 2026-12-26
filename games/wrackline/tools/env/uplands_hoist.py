"""North Hoist. Fixed headframe and over-wall catwalk. The game moves the cage and plunger."""
POST = (80, 4, -202)
DECK = (78.55, 4, -203.35)
LANDING = 9.16  # nine metres of travel above the 16 cm sill


def layout(s):
    x, y, z = POST
    s.exit("Hoist", "North Hoist", x, z, y=y, yaw=180, board=DECK)
    s.at("hoist_control", "thin", x, z, .34, .34, 1.24, y, draw=False)
    x, y, z = DECK
    for side in (-1, 1):
        s.at("hoist_mast", "thin", x + side*1.49, z-.72, .66, 2.02, 12.62, y, draw=False)
        s.at("hoist_foot", "concrete", x + side*1.49, z-.72, .78, 2.24, .48, y, draw=False)
        s.at("catwalk_pier", "concrete", x + side*.94, z-8, .52, .65, 9, y, draw=False)
    s.at("hoist_beam", "thin", x, z, 3.83, 1.46, 1.27, y+11.82, draw=False)
    s.at("catwalk", "thin", x, z-8.5, 2.24, 15, .32, y+LANDING-.32, draw=False)


def control(m):
    m.push(*POST)
    m.box((-.23, -.08, -.23), (.23, .13, .23), .025, "cast")
    m.box((-.11, .13, -.11), (.11, .94, .11), .02, "frame")
    m.box((-.17, .82, -.17), (.17, 1.16, .17), .024, "steel", skip="")
    m.box((-.138, .87, .155), (.138, 1.12, .18), .012, "blue")
    for x in (-.15, .15):
        for z in (-.15, .15):
            m.lathe((x, .13, z), "y", [(0,.027), (.035,.027), (.035,0)], 6)
    m.lathe((0, 1.16, 0), "y", [(0,.15), (.025,.14), (.025,.098)], 18, "rubber")
    m.tube([(0,.94,-.13), (0,.8,-.19), (0,.4,-.19), (0,.28,-.32), (0,.28,-1.3)], .032, 6)
    m.pop()


def mast(m):
    m.box((-.39,-.15,-1.84), (.39,.48,.4), .055, "cast")
    for z in (0, -1.44):
        m.box((-.315,.48,z-.31), (.315,.57,z+.31), .02, "frame")
        for x in (-.23,.23):
            for k in (-.22,.22):
                m.lathe((x,.57,z+k), "y", [(0,.043), (.063,.043), (.063,0)], 6)
        m.box((-.16,.57,z-.17), (.16,12.6,z+.17), .022, "steel")
        for h in (1.4,4.1,6.8,9.5,12.2):
            m.box((-.19,h-.14,z-.21), (.19,h+.14,z+.21), .015, "frame", skip="")
    for i in range(4):
        y = 1.4 + 2.7*i
        for z in (0,-1.44):
            m.tube([(-.04 if z else .04,y,z), (-.04 if z else .04,y+2.7,-1.44-z)], .078, 6, "steel")
    m.box((-.12,.48,-1.42), (.12,1.42,0), .025, "hull")
    for y in (.82,1.06):
        m.box((-.13,y,-1.42), (.13,y+.09,0), 0, "blue")
    # Both guide faces stand 8 cm off the descending deck.
    for x in (-.24,.24):
        m.box((x-.085,.02,-.08), (x+.085,11.89,.08), .014, "frame")


def bridge(m):
    h = LANDING
    m.box((-1.12,h-.32,-16), (1.12,h,-1), .025, "steel", skip="")
    for x in (-.94,.94):
        m.box((x-.26,-.12,-8.325), (x+.26,h-.32,-7.675), .055, "cast")
        m.box((x-.26,-3,-16), (x+.26,h-.32,-15.35), .055, "cast")
        m.box((x-.12,h,-16), (x+.12,h+.16,-1), .018, "frame")
        for i in range(11):
            z = -1.07 - i*1.48
            m.tube([(x,h,z),(x,h+1.13,z)], .044, 6, "steel")
        for y in (h+.59,h+1.13):
            m.tube([(x,y,-16),(x,y,-1)], .043, 6, "steel")
        for z in (-8,-15.7):
            for direction in (1,-1):
                if z + 2*direction > -16:
                    m.tube([(x,h-2.3,z),(x,h-.3,z+2*direction)], .12, 6, "frame")
    # Stairs down the far side of the perimeter, ending below the rising ground.
    for i in range(62):
        m.box((-1,h-.18*i-.2,-16.28-.28*i), (1,h-.18*i,-16-.28*i), 0, "cast", skip="")
    for x in (-.94,.94):
        for i in range(0,62,5):
            z = -16-.28*i
            m.tube([(x,h-.18*i-.12,z),(x,h-.18*i+1.13,z)], .044, 6, "steel")
        for y,r in ((1.13,.046),(-.23,.18)):
            m.tube([(x,h+y,-16),(x,h+y-10.8,-32.8)], r, 6, "steel")


def draw(s, m):
    control(m)
    m.push(*DECK)
    bridge(m)
    for side in (-1,1):
        m.push(side*1.49,0,0)
        mast(m)
        m.pop()
    # Twin grooved drums on a common driveshaft, cable tangent at z=0.
    for z in (-.93,.38):
        m.box((-1.915,11.82,z-.15), (1.915,12.51,z+.15), .04, "steel", skip="")
    m.lathe((0,12.2,-.38), "x", [(-1.86,.12),(1.86,.12)], 10, "frame")
    for side in (-1,1):
        m.lathe((side*.97,12.2,-.38), "x",
                [(-.29,.12),(-.29,.48),(-.22,.48),(-.22,.38),(.22,.38),(.22,.48),(.29,.48),(.29,.12)],
                16, "frame")
        m.box((side*1.49-.22,12.1,-.86), (side*1.49+.22,13.05,.36), .04, "hull", skip="")
    m.box((-2,13.03,-1.14), (2,13.15,.68), .025, "steel", skip="")
    m.box((-.84,11.97,.52), (.84,12.37,.56), .018, "blue", skip="")
    m.box((-.63,11.77,.26), (.63,11.84,.42), .02, "lamp", skip="")
    m.pop()
