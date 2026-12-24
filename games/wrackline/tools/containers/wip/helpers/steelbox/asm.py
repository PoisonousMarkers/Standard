import re
p='/home/user/standard/games/wrackline/tools/containers/steelbox.py'
s=open(p).read()
D='# ------------------------------------------------------------------------------------------------ '
S=s.split(D)
old=S[1]
def fn(n):
    m=re.search(r'^def '+n+r'\(.*?(?=^def |^[A-Z_]+ = |\Z)',old,re.S|re.M); return m.group(0)
head='''"""Stores box and cargo box: a chest and a freight pod, dark frames with thick painted plates bolted on, one with a lid and one with a door."""
import marks
from box import *
from tech import *
from PIL import Image, ImageDraw, ImageFilter

OLIVE = armour("olive", "#272B21", rust=.12, dirt=.60, fade=.35, patches=.05)         # the chest's plates
OLIVE2 = armour("olive2", "#30322C", rust=.12, dirt=.60, fade=.35, patches=.05)       # one that has been replaced
KHAKI = "#66644F"                                                        # marks on the olive
BRICK = armour("brick", "#2E231D", rust=.12, dirt=.60, fade=.35, patches=.05)         # the freight pod's plates
PATCH = armour("brick_patch", "#2C2825", rust=.12, dirt=.60, fade=.35, patches=.05)   # those that have been replaced
INK = "#6A6354"                                                          # marks on the brown
LINING = plastic("lining", "#2C2D2B", rough=.8, wear=.25, dirt=.5, fade=0)            # inside: LINER without its blue
LIB["bar"] = dict(kind="bare", col="#5C5F5E", rough=.66, rust=.12, dirt=.6)       # dull zinc: locking bar, handle, latches
LIB["worn"] = dict(kind="bare", col="#74766F", rough=.5, rust=.18, dirt=.45)       # iron that slides on iron
LIB["cast"] = dict(kind="bare", col="#3A3D3E", rough=.62, rust=.14, dirt=.6)       # hinges, guides, keepers
LIB["grip"] = dict(kind="soft", col="#121211", rough=.7, grain=.003, bump=.35, dirt=.12)
LIB["mat"] = dict(kind="soft", col="#1D1F20", rough=.85, grain=.003, bump=.4, dirt=.35)
LIB["webbing"] = dict(kind="soft", col="#3E4136", rough=.95, grain=.002, bump=.6, dirt=.5)
LIB["pocket"] = dict(kind="bare", col="#2A2928", rough=.8, rust=.35, dirt=.8)


'''
stores=open('stores_new.py').read()
out=head+D+'plates and small parts'+S[5][len('plates that stand on a skin'):].rstrip()+'\n\n\n'+fn('bar').rstrip()+'\n\n\n'+fn('block').rstrip()+'\n\n\n'+D+'wear that has a cause'+S[2][len('rust that has a cause'):]+D+S[3]+stores.rstrip()+'\n\n\n'+D+S[6]
open(p,'w').write(out)
