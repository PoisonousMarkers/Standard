MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1)); I=None
sk=skeleton("/mnt/project-files/art/wrackline/codex-night/robots/v02/picker.glb")
LO["wheel"]=join([dup(LO["wheel_FL"],"w")]+[turned(LO["wheel_FL_"+r],NC[r],AX,"w"+r) for r in NC],"wheel")
T=Matrix.Translation((0,.578,0))
base=join([dup(LO["head"],"h"),dup(LO["lamp"],"l")],"mount")
P_=[("body_mount_hull",LO["body"],"hull",I,None),("weak_battery",LO["weak_battery"],"battery_cell",I,None),("weak_battery",LO["weak_battery_glow"],"battery_cell",I,"Strike amber"),
 ("body_emitter_mount",base,"gun",I,None),("eye_lamp",LO["lamp_glow"],"gun",I,"Status")]
for s,m in (("L",I),("R",MX)):
    P_+=[("part_emitter_"+s,LO["emitter_L"],"emitter_"+s,m,None),("part_emitter_"+s,LO["emitter_L_glow"],"emitter_"+s,m,"Strike red")]
    X=m or Matrix.Identity(4)
    P_+=[("body_arm_F"+s,LO["arm_FL"],"arm_F"+s,X,None),("body_arm_R"+s,LO["arm_FL"],"arm_R"+s,X@MY,None),("part_wheel_F"+s,LO["wheel"],"wheel_F"+s,I if s=="L" else T.inverted()@MX@MY,None),("part_wheel_R"+s,LO["wheel"],"wheel_R"+s,T if s=="L" else MX@MY,None)]
write(W+"picker.glb",sk,P_,{"albedo":jpeg(pics["albedo"],93),"orm":jpeg(pics["orm"],91),"normal":jpeg(pics["normal"],94)},"picker",
 glow={"Strike amber":dict(color=(1,.29,.012),strength=1.3,base=(1,.30,.02),tex=1),"Strike red":dict(color=(1,.01,.004),strength=.55,base=(.35,.01,.008),tex=1),"Status":dict(color=(1,1,1),strength=2,tex=1)})
