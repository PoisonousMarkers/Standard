"""Game versions of the style C robots: the reference's own geometry with the few changes the game needs."""
import bpy, inspect, os, sys
sys.path.insert(0, "/root/work/src")
import style_c as C, real as R, kit
import textwrap
def patched(fn, reps, name):
    s = inspect.getsource(fn)
    for a, b in reps:
        assert s.count(a) == 1, (s.count(a), a)
        s = s.replace(a, b)
    SRC[name] = s
    ns = dict(C.__dict__); exec(compile(s, name, "exec"), ns); return ns[fn.__name__]
SRC = {}
REAR = '''
    # game: big radiator louvres at the back, behind them sits the weak point
    prism([(.598, .752), (.598, .962), (.668, .950), (.668, .760)], .452, "graphite", bevel=.008)
    box((.424, .010, .182), (0, .670, .855), "glass", bevel=.002)
    for k in range(6):
        box((.418, .030, .024), (0, .682, .782 + k * .0292), "shell2", rot=(-32, 0, 0), bevel=.003)
    for s in (-1, 1):
        box((.012, .040, .196), (s * .214, .684, .855), "graphite", bevel=.003)
    rod((-.215, .672, .957), (.215, .672, .957), .009, "steel", seg=20)
    for sy in (-1, 1):'''
drover = patched(C.fighter, [
    ("ring(.36, 1, 1), ring(.60, .82, .70), ring(.66, .62, .42, -.01)]", "ring(.36, 1, 1), ring(.56, .93, .90), ring(.62, .84, .76)]"),
    ("    for sy in (-1, 1):\n        # end faces", REAR + "\n        # end faces"),
    ('        box((.24, .010, .046), (0, sy * .672, .835), "graphite", bevel=.003)\n        grille((0, sy * .684, .835), .20, .032, 4, normal=(0, sy, 0), depth=.012)\n        for x in (-.075, 0, .075):\n            optic((x, sy * .664, .874), (0, sy, 0), .011, depth=.012)\n',
     '        if sy < 0:\n            box((.24, .010, .046), (0, sy * .672, .835), "graphite", bevel=.003)\n            grille((0, sy * .684, .835), .20, .032, 4, normal=(0, sy, 0), depth=.012)\n            for x in (-.075, 0, .075):\n                optic((x, sy * .664, .874), (0, sy, 0), .011, depth=.012)\n'),
    ('box((.05, .05, .018), (0, sy * .655, .785)', 'box((.05, .05, .018), (0, sy * .655, .785 if sy < 0 else .735)'),
    ('torus((0, sy * .685, .785)', 'torus((0, sy * .685, .785 if sy < 0 else .730)'),
    ('            led((sx * .115, sy * .668, .834)', '            sy < 0 and led((sx * .115, sy * .668, .834)'),
], "drover")
ITEMS = dict(drover=(drover, .9, False))

DROVER = SRC["drover"]
