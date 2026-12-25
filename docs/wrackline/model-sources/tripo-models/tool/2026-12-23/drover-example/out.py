# writes the game file from lo and pics
NEW=dict(arm=(.290,.8692,.419),shin=(.430,.7222,.7985))
mv={}
for s,sx in (("L",-1),("R",1)):
    for e,sz in (("F",-1),("R",1)):
        mv["arm_"+e+s]=(sx*NEW["arm"][0],NEW["arm"][1],sz*NEW["arm"][2]); mv["shin_"+e+s]=(sx*NEW["shin"][0],NEW["shin"][1],sz*NEW["shin"][2])
mv["louvre"]=(0,.9575,.6725); mv["vent"]=(0,.856,.640); mv["gun"]=(0,1.168,-.100); mv["barrel"]=(0,1.168,-.2248); mv["muzzle"]=(0,1.168,-1.060)
mv["eye"]=mv["lamp"]=(0,1.427,.130)
sk=skeleton("/mnt/project-files/art/wrackline/codex-night/robots/v02/drover.glb",move=mv)
I=None
def twin(o):
    """The same piece for the other side, drawn mirrored, with the same place on the sheet."""
    n=dup(o,o.name+"_R"); n.data.transform(MX); n.data.flip_normals(); return n
def whole(name,parts):
    c=[dup(p,name+"_"+str(i)) for i,p in enumerate(parts)]; return join(c,name+"_all")
hullw=whole("body_hull",[lo["body_hull"],lo["hull_nose"],lo["hull_flank"],twin(lo["hull_flank"])])
turw=whole("body_turret",[lo["body_turret"],lo["turret_flank"],twin(lo["turret_flank"])])
P=[("body_hull",hullw,"hull",I,None),("body_frame",lo["body_frame"],"hull",I,None),("weak_vent",lo["weak_vent_glow"],"hull",I,"Radiator"),("weak_vent",lo["weak_vent_dark"],"hull",I,None),
   ("plate_hull_F",lo["plate_hull_F"],"hull",I,None),("plate_hull_L",lo["plate_hull_L"],"hull",I,None),("plate_hull_R",lo["plate_hull_L"],"hull",MX,None),("plate_hull_B",lo["plate_hull_B"],"louvre",I,None),
   ("body_turret",turw,"turret",I,None),("plate_turret_L",lo["plate_turret_L"],"turret",I,None),("plate_turret_R",lo["plate_turret_L"],"turret",MX,None),
   ("part_gun",lo["part_gun"],"gun",I,None),("part_mast",lo["part_mast"],"turret",I,None),("eye_lamp",lo["eye_lamp"],"turret",I,"Status")]
for k,m in LEGS.items(): P+=[("body_arm_"+k,lo["body_arm"],"arm_"+k,m,None),("body_shin_"+k,lo["body_shin"],"shin_"+k,m,None),("body_steer_"+k,lo["body_steer"],"steer_"+k,m,None),("part_wheel_"+k,lo["part_wheel"],"wheel_"+k,m,None)]
GLB="/root/work/glb/drover_game.glb"
write(GLB,sk,P,{"albedo":jpeg(pics["albedo"],93),"orm":jpeg(pics["orm"],91),"normal":jpeg(pics["normal"],94)},"drover",glow={"Radiator":dict(color=(1,.26,.008),strength=2,base=(.25,.06,.005)),"Status":dict(color=(1,1,1),strength=2)})
