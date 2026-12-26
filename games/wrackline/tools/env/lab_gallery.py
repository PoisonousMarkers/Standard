"""Upper instrument room, service galleries and matching specimen hardware for field_lab."""
import math
import dress

UP = 5.45
# x, base, z, number of bars (zero for the dispenser). +Z is the front.
PANELS = [(-16, UP, -4, 1), (16, .08, -4, 2), (-4.5, .08, 7, 0)]
# Leave the atrium and the two inclined passenger ways open.
ROOF = [(-25, -4, -17, 2.5), (-25, -23.5, 2.5, 11), (-20, -4, 2.5, 11), (-25, -4, 11, 17),
        (-4, 4, -17, 2), (-4, 4, 10, 17),
        (4, 25, -17, 5.5), (4, 9.5, 5.5, 14.5), (12.7, 25, 5.5, 14.5), (4, 25, 14.5, 17)]


def plan(s, floor):
    # Two paths up from inside and a fire escape from the service road.
    s.ramp("gallery_incline", -23.5, -20, 2.5, 14.5, UP, floor, "z")
    s.ramp("gallery_incline", 9.5, 12.7, 2.4, 14.5, floor, UP, "z")
    s.ramp("gallery_incline", 25, 39, 4, 7.4, UP, 0, "x")
    for x0, x1, z0, z1 in [(-25,-24.88,-17,17), (-25,25,-17,-16.88), (-25,25,16.88,17),
                           (24.88,25,-17,4), (24.88,25,7.4,17), (-23.5,-20,11,11.12),
                           (-23.62,-23.5,2.5,11), (9.38,9.5,5.5,14.5), (12.7,12.82,5.5,14.5),
                           (9.5,12.7,5.38,5.5), (-4.12,-4,2,10), (4,4.12,2,10),
                           (-4,4,1.88,2), (-4,4,10,10.12)]:
        s.box("walk_rail", "thin", x0, x1, z0, z1, UP, UP+1)
    # The west landing opens onto an instrument room. The outer gallery bypasses it.
    for x in (-19.5, -6.5):
        s.wall("upper", x, x, -13, 9, 4, [(0,3.4,3), (-9,4,3,1.1), (5.5,4,3,1.1)],
               t=.32, y=UP, kind="hull")
    for z in (-13, 9):
        s.wall("upper", -19.5, -6.5, z, z, 4, [(-16,3.2,3), (-10,4,3,1.1)],
               t=.32, y=UP, kind="hull")
    s.box("roof", "roof", -20, -6, -13.5, 9.5, UP+4, UP+4.4)
    s.room("Optical bench", -19.3, -6.7, -12.8, 8.8, UP, UP+4, "dim")
    for z in (-8, 3):
        s.lamp(-13, UP+3.9, z, 9, 10, (.95,1,.89))
    s.at("collimator", "thin", -10, -6, 2.2, 7.6, 1.6, UP)
    s.at("collimator", "thin", -10, 4, 2.2, 4, 1.6, UP)
    for x, y, z, stripes in PANELS:
        s.at("optics_panel", "thin", x, z, 2 if stripes else 5.6, 1, 2.25, y, draw=False)
    # Attached signal conduit fittings and the rooftop fan housings.
    for x in (-2.5, 2.5):
        s.at("exhaust", "thin", x, -10, 2.6, 3, 1.6, UP)
    s.shot("upper", (-18.4, UP+1.72, 2.4), (-13, UP+1.3, -4), 67)
    s.shot("single", (-16, UP+1.62, -.7), (-16, UP+1.28, -4), 55)
    s.shot("double", (16, floor+1.62, -.7), (16, floor+1.28, -4), 55)
    s.shot("specimens", (-4.5, floor+1.57, 11.7), (-4.5, floor+1.33, 7), 52)
    s.shot("service", (35, 3.46, 5.7), (13, 7, 3), 68)


@dress.look("gallery_incline")
def incline(m, lo, hi, q):
    axis, a, b = q["ramp"]
    u, v = (0,2) if axis == "x" else (2,0)
    m.prism([(lo[u],lo[1]), (hi[u],lo[1]), (hi[u],b), (lo[u],a)],
            "z" if u == 0 else "x", lo[v], hi[v], "cast")
    for j in range(30):
        t = (j+.5)/30
        h, d = a+(b-a)*t, lo[u]+(hi[u]-lo[u])*t
        p, r = [*lo], [*hi]
        p[1], r[1], p[u], r[u] = h-.015, h+.018, d-.025, d+.025
        m.box(p, r, .005, "steel", near=True)


@dress.look("collimator")
def collimator(m, lo, hi, q):
    """A succession of lens cells with threaded barrels on a common rail."""
    x, _, z = (lo+hi)/2
    n = int((hi[2]-lo[2])/1.2)
    m.box(lo, (hi[0], UP+.89, hi[2]), .04, "steel")
    for dx in (-.52, .52):
        m.tube([(x+dx, UP+.925, lo[2]), (x+dx, UP+.925, hi[2])], .07, 8, "steel")
    for i in range(n):
        p = (x, UP+1.3, lo[2]+(i+.5)*(hi[2]-lo[2])/n)
        m.lathe(p, "z", [(-.41,.26),(-.37,.32),(-.3,.32),(-.29,.27),(.22,.27),(.23,.34),
                          (.38,.34),(.38,.22),(.3,.22)], 16, "steel")
        m.lathe(p, "z", [(-.4,0),(-.4,.25),(.32,.225),(.32,0)], 16, "lab_glass")
        for j in range(6):
            h = -.25+.07*j
            m.lathe(p, "z", [(h,.28),(h+.038,.28)], 16, "rubber", True)
        m.box((x-.7,UP+.95,p[2]-.15), (x+.7,UP+1.15,p[2]+.15), .025, "lab_enamel")
        for sign in (-1,1):
            m.box((x+sign*1.11,UP+.16,p[2]-.42), (x+sign*1.14,UP+.74,p[2]+.42), .01, "seal")


@dress.look("exhaust")
def fans(m, lo, hi, q):
    x, y, z = (lo+hi)/2
    m.box(lo, hi, .08, "steel")
    m.lathe((x,hi[1],z), "y", [(0,1.11),(.12,1.08),(.12,.98),(.02,.98),(.02,0)], 20, "rubber")
    for angle in range(0,360,45):
        m.push(x,hi[1],z,angle)
        m.box((-.18,.03,.15), (.15,.08,.91), .02, "steel")
        m.pop()
    for j in range(9):
        t = -.84+j*.21
        d = math.sqrt(1-t*t)
        m.tube([(x-d,hi[1]+.13,z+t), (x+d,hi[1]+.13,z+t)], .015, 5, "steel", True)
    for sign in (-1,1):
        for j in range(9):
            h = y-.5+j*.13
            m.box((x-1,h,z+1.5*sign), (x+1,h+.067,z+1.57*sign), .015, "lab_enamel")


def stripes(m, part, count, y, z):
    for i in range(count):
        part(m, (i-(count-1)/2)*.245, y, z, .126, .37, .025, "lab_ivory", .006)


def rack(m, part, count, specimens):
    part(m, 0, 1.11, -.22, 1.78, 2.22, .53, "lab_enamel", .065)
    part(m, 0, 1.24, .07, 1.63, 1.12, .06, "seal")
    part(m, 0, .36, .22, 1.76, .72, .53, "steel")
    part(m, 0, 1.99, .23, 1.75, .5, .54, "lab_enamel")
    stripes(m, part, count, 2, .51)
    for i in range(specimens):
        x = (i-(specimens-1)/2)*.53
        p = (x, .72, .30)
        # Each sealed jar has an ivory float, a dark green meniscus and two retaining clips.
        m.lathe(p, "y", [(0,.21),(.08,.21),(.08,.176),(.89,.176),(.89,.215),(1.02,.215)], 14, "steel")
        m.lathe(p, "y", [(.10,.18),(.16,.20),(.81,.2),(.88,.18)], 16, "lab_glass")
        m.lathe(p, "y", [(.21,.204),(.26,.204),(.26,.199)], 16, "lab_ivory")
        m.lathe(p, "y", [(.79,.202),(.83,.202)], 16, "lab_ivory")
        m.tube([(x-.05,.99,.49),(x+.045,1.14,.503),(x-.04,1.31,.501),(x+.032,1.48,.493)],
               .033, 6, "lab_index")
        for sign in (-1,1):
            part(m, x+sign*.138, 1.21, .461, .014, .49, .012, "lab_ivory", 0, True)
    part(m, 0, 1.724, .454, 1.63, .018, .05, "lamp", .002)


def cabinet(m, part, legend, count):
    # Front plane z=.50. The handwheel, hatch and all readouts are live in play.
    part(m, 0, 1.125, -.065, 1.96, 2.25, .87, "lab_enamel", .065)
    part(m, 0, .33, .405, 1.9, .65, .19, "steel")
    part(m, 0, 1.04, .43, 1.78, .78, .14, "lab_enamel")
    part(m, 0, 1.54, .428, 1.66, .22, .144, "seal", .01)
    part(m, 0, 1.945, .42, 1.92, .59, .16, "steel")
    for j in range(5):
        part(m, 0, .165+j*.085, .507, 1.28, .035, .016, "seal", 0, True)
    for sign in (-1, 1):
        for y in (.09,.55,1.79,2.12):
            m.lathe((sign*.865,y,.49), "z", [(0,.029),(.035,.029),(.035,0)], 6, "steel", True)
    if count:
        stripes(m, part, count, 1.95, .51)
    else:
        legend(m, "OPTICS", 0, 1.95, .53, .275)
        for sign, marks, jars in [(-1,1,2),(1,2,3)]:
            m.push(sign*1.89, 0, 0)
            rack(m, part, marks, jars)
            m.pop()


def services(m, part):
    # Individual feed pipes run to the corresponding specimen banks over the service aisles.
    feeds = [[(-16,7.64,-4.2),(-16,8.6,-4.2),(-15.6,8.92,-4.2),(-6.6,8.92,-4.2),
              (-6.39,8.64,-4.2),(-6.39,8.64,6.7),(-6.39,8.3,7),(-6.39,2.27,7)],
             [(16,2.25,-4.2),(16,3.67,-4.2),(16,4,-3.87),(16,4,.1),(15.7,4,.4),
              (-2.31,4,.4),(-2.61,4,.7),(-2.61,4,6.68),(-2.61,3.68,7),(-2.61,2.27,7)]]
    for i, path in enumerate(feeds):
        for j in range(i+1):
            m.push(j*.185, 0, j*.185)
            m.tube(path, .076, 8, "lab_ivory")
            for a,b in zip(path,path[1:]):
                length = math.dist(a,b)
                if length < 1: continue
                for k in range(math.ceil(length/2)):
                    t = (k+.5)/math.ceil(length/2)
                    tube = [tuple(u+(v-u)*(t+d/length) for u,v in zip(a,b)) for d in (-.06,.06)]
                    m.tube(tube, .097, 8, "steel")
            m.pop()
    # Branches on the return manifold, with paired flanges and hand-operated isolation wheels.
    for side in (-1, 1):
        m.push(23.5*side, 0, 0, -90*side)
        for y in (3.81,4.31):
            m.tube([(-15.6,y,0),(15.6,y,0)], .16, 10, "steel")
            for x in range(-14,15,4):
                m.lathe((x,y,0), "x", [(-.115,.16),(-.115,.24),(-.023,.24),(-.023,.19),
                                      (.023,.19),(.023,.24),(.115,.24),(.115,.16)], 12, "steel")
                for j in range(6):
                    a = j*math.pi/3
                    m.lathe((x,y+.205*math.cos(a),.205*math.sin(a)), "x",
                            [(-.15,0),(-.15,.02),(.15,.02),(.15,0)], 6, "seal", True)
        for x in (-5,5):
            m.tube([(x,3.81,0),(x,3.45,0),(x,3.25,-.16),(x,3.25,-.5)], .112, 8, "steel")
            m.lathe((x,3.35,.05), "z", [(0,.065),(.3,.065),(.3,0)], 8, "steel")
            m.tube([(x+.24*math.cos(i*math.pi/9),3.35+.24*math.sin(i*math.pi/9),.31)
                    for i in range(18)], .03, 6, "lab_enamel", closed=True)
            for i in range(3):
                a = math.tau*i/3
                m.tube([(x,3.35,.31),(x+.24*math.cos(a),3.35+.24*math.sin(a),.31)], .02, 5, "steel")
        m.pop()


def wayfinding(m, part, legend):
    # Hanging legends read from outside all four entrances. A second pair faces the side rooms.
    for x,z,yaw,h in [(0,15.42,0,3.32), (0,-15.42,180,3.32), (23.3,0,90,3.22),
                      (-23.3,0,-90,3.22), (-9.35,0,-90,3.28), (9.35,0,90,3.28)]:
        m.push(x,h,z,yaw)
        part(m, 0, 0, 0, 3.44, .64, .12, "lab_enamel")
        legend(m, "ARCHIVE", 0, 0, .09, .385)
        for dx in (-1.4,1.4):
            part(m, dx, (5-h)/2, 0, .06, 5-h, .06)
        part(m, 0, -.305, .068, 2.8, .025, .023, "lab_index", 0)
        m.pop()
    # The corresponding aisle marks are visible from the dispenser and both ramp landings.
    for x,z,yaw,n in [(-8.73,2.75,90,1), (8.73,2.75,-90,2),
                       (16,-3.92,0,2)]:
        m.push(x,2.98,z,yaw)
        part(m, 0, 0, 0, .95, .68, .11, "lab_enamel")
        stripes(m, part, n, 0, .065)
        for dx in (-.33,.33):
            part(m, dx, 1, 0, .032, 2, .032)
        m.pop()
    # The reader can also be recognised from the back as one comes past the banks of tapes.
    m.push(0, 2.72, -5)
    for yaw in (0, 180):
        m.push(0,0,0,yaw)
        legend(m, "ARCHIVE", 0, 0, .118, .37)
        m.pop()
    part(m, 0, 0, 0, 3.12, .67, .16, "lab_enamel")
    for x in (-1.22,1.22):
        part(m, x, 1.3, 0, .052, 2.6, .052)
    m.pop()
    # Porcelain inlays turn toward the reader. The break in the northern line skirts the cabinet.
    for x,z,yaw,n in [(0,14.6,0,11), (-22,0,-90,14), (22,0,90,14), (0,-14,180,4),
                      (2.1,-8.3,180,4), (0,-1,0,2)]:
        m.push(x,.088,z,yaw)
        for i in range(n):
            dz = -i*1.52
            for sign in (-1,1):
                m.face([(0,0,dz-.22), (sign*.37,0,dz+.04), (sign*.37,0,dz+.20), (0,0,dz-.06)],
                       (0,1,0), "lab_ivory")
        m.pop()


def finish(m, part, legend):
    for x,y,z,count in PANELS:
        m.push(x,y,z)
        cabinet(m, part, legend, count)
        m.pop()
    services(m, part)
    wayfinding(m, part, legend)
