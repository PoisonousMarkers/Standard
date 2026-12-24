p='/home/user/standard/games/wrackline/tools/containers/steelbox.py'
s=open(p).read()
def r(a,b,n=1):
    global s
    assert a in s,a
    s=s.replace(a,b) if n==0 else s.replace(a,b,n)
r('armour("brick", "#43281F", rust=.20, dirt=.60, fade=.30)            ','armour("brick", "#30221B", rust=.12, dirt=.60, fade=.35, patches=.05)')
r('armour("brick_patch", "#3A332E", rust=.20, dirt=.60, fade=.30)','armour("brick_patch", "#2C2825", rust=.12, dirt=.60, fade=.35, patches=.05)')
r('INK = "#7A7262"','LINING = plastic("lining", "#2C2D2B", rough=.8, wear=.25, dirt=.5, fade=0)      # inside: LINER without its blue\nINK = "#6A6354"')
i=s.index('# ------------------------------------------------------------------------------------------------ cargo box')
s=s[:i]+s[i:].replace('LINER','LINING')
r('"#6F6A5A", .55)','"#4E4A3E", .6)')
r('cup = (.110, lz, .250, .150)','cup = (.092, lz, .236, .150)')
r('ex = lx - .333','ex = lx - .314')
r('(.840, .740, .056, .432), (.832, .732, .055, .412), (.60, .50, .05, .412)], GRAPHITE, at=(0, cy, 0))','(.840, .740, .056, .432), (.832, .732, .055, .412), (.60, .50, .05, .412)], GRAPHITE, at=(0, cy, 0), seg=1)')
open(p,'w').write(s)
