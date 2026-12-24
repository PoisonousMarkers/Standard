s=open('safe_only.py').read()
R=[('SAFE = armour("vault", "#2C322F", wear=.5)','SAFE = armour("vault", "#1A1E1C", wear=.30, fade=.15, dirt=.42)'),
('SAFE_OLD = armour("vault_old", "#383B34", wear=.75, rust=.3)            #','SAFE_OLD = armour("vault_old", "#232423", wear=.42, rust=.28, fade=.15)     #'),
('SAFE_BODY = armour("vault_body", "#1C201F", wear=.55)','SAFE_BODY = armour("vault_body", "#0E1110", wear=.30, fade=.15, dirt=.5)\nRING = plastic("dial_ring", "#0B0C0D", rough=.5, wear=.2, dirt=.15, fade=0)'),
('LIB["mat"] = dict(kind="soft", col="#5A5E5E"','LIB["mat"] = dict(kind="soft", col="#34383A"'),
('(x, -.2960, z), (0, -1, 0), GRAPHITE, seg=56','(x, -.2960, z), (0, -1, 0), RING, seg=56'),
('(.0024 if i % 9 == 0 else .0012, .0006), (.0024 if i % 9 == 0 else .0012, .0006)','(.0034 if i % 9 == 0 else .0018, .0008), (.0034 if i % 9 == 0 else .0018, .0008)'),
('(.26, .20), "#5D615E", .35)','(.26, .20), "#4A4E4B", .15)'),
('(.36, .36), "#5D615E", .45)','(.36, .36), "#4A4E4B", .25)'),
('(0, -.1890, MID), FRAME','(0, -.1890, MID), SAFE'),
('LIB["foam_low"]','LIB["foam_wall"] = dict(kind="soft", col="#2B2E30", rough=.97, grain=.003, bump=.5, dirt=.25)\nLIB["foam_low"]'),
('col="#2A2D2F", rough=.97','col="#15171A", rough=.97'),
]
for a,b in R:
    assert a in s,a; s=s.replace(a,b)
s=s.replace('"#5A5E5B", .4)','"#4A4E4B", .3)').replace('"#121414", .55','"#050606", .45').replace('"#101212", .5','"#050606", .45')
a=s.index('CASE = armour("case_plate"'); b=s.index('SAFE = armour(')
s=s[:a]+'''CASE = armour("case_plate", "#292C2C", wear=.33, rust=.06, fade=.15, dirt=.42)
CASE_OLD = armour("case_plate_old", "#1D2020", wear=.42, rust=.08, fade=.15, dirt=.5)     # a plate that has been replaced
SHELL = plastic("case_shell", "#0D0F10", rough=.62, wear=.30, dirt=.45, fade=.15, under="#4A4D4F")
BUMPER = plastic("bumper", "#08090A", rough=.84, wear=.45, dirt=.55, fade=.12, under="#3C3F41")
'''+s[b:]
s=s.replace('SHOTS = {}',open('case_part.py').read()+'SHOTS = {}')
s=s.replace('col="#7C8081"','col="#64686A"')
open('new.py','w').write(s)
