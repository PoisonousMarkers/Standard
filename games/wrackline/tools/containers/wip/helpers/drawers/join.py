D='/tmp/h/drawers/'
o=open(D+'drawers_oldlook.py').read()
def fn(n):
    i=o.index('def '+n+'('); import re
    m=re.search(r'\n\n\n',o[i:]); return o[i:i+m.end()]
head='''"""Two chests of drawers: a robot mechanic's cart and a low chest for plans and instruments. The top drawer comes out."""
from PIL import Image, ImageDraw, ImageFilter

from box import *
from tech import *

GREEN = armour("cart_green", "#191F1C", wear=.24, dirt=.40, fade=.15, rust=.16)
SPARE = armour("cart_spare", "#34393A", wear=.6, dirt=.6)                # a side plate from another cart
RAIL = paint("cart_rail", "#1C1F20", rough=.45, wear=-.1, rust=.12, dirt=.3, fade=.1, primer="#30312D", patches=.1)
TOP = plastic("composite", "#1E1D1A", rough=.7, wear=.35, dirt=.35, fade=.2, under="#59574F")
BROWN = armour("plan_brown", "#28231F", wear=.28, dirt=.42, fade=.15, rust=.16)
SPARE2 = armour("plan_spare", "#2B2E2B", wear=.4, dirt=.5, fade=.2)      # a front from another chest
INLAY = plastic("plan_inlay", "#141617", rough=.62, wear=.3, dirt=.25, fade=.1, under="#4E504E")
GREY = paint("drawer_grey", "#2B3032", rough=.55, wear=-.35, rust=0, dirt=.55, fade=0, primer="#24272A", patches=.1)
LIB["cap"] = dict(kind="bare", col="#4C4F50", rough=.48, rust=.12, dirt=.6)          # bolts and fittings that keep their zinc
LIB["handled"] = dict(kind="bare", col="#535452", rough=.36, rust=.10, dirt=.25)     # steel that hands have rubbed bare
LIB["ribbed"] = dict(kind="soft", col="#1C1D1C", rough=.78, dirt=.55)
LIB["tyre"] = dict(kind="soft", col="#161716", rough=.80, dirt=.35)
LIB["rag_oily"] = dict(kind="soft", col="#2B2824", rough=.92, grain=.0025, bump=.6, dirt=.5)
LIB["chart"] = dict(kind="soft", col="#5E5F55", rough=.80, grain=.0015, bump=.12, dirt=.30)
LIB["card"] = dict(kind="soft", col="#26241E", rough=.9, dirt=.4)


'''+'# '+'-'*96+' helpers\n'
body=head+fn('rounded')+fn('sheet')+fn('placed')+open(D+'facet.py').read()+fn('gone')+o[o.index('def blobs('):o.index('# '+'-'*96+' the workshop')]
t=open(D+'part_tool.py').read()
t=t.replace('.008, "handled", axis="y", at=-.2640','.008, "cap", axis="y", at=-.2640').replace('kit.prism(rail, .360, "zinc"','kit.prism(rail, .360, "cap"')
t=t.replace('(lx, -.251, lz), (0, -1, 0), "zinc"','(lx, -.251, lz), (0, -1, 0), "cap"')
open('/home/user/standard/games/wrackline/tools/containers/drawers.py','w').write(body+t+open(D+'part_chart.py').read())
