"""Reads the finished file again and checks it. python3 check.py GLB"""
import sys; sys.path[:0]=["/root/work/gk","/root/work/drover"]
import json, struct, numpy as np, math
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
import gk
P=sys.argv[1]; b=open(P,"rb").read(); n=struct.unpack("<I",b[12:16])[0]; js=json.loads(b[20:20+n]); bb=b[28+n:]
CT={5126:("f4",4),5123:("u2",2),5125:("u4",4),5121:("u1",1)}; NC=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4,MAT4=16)
def acc(i):
    a=js["accessors"][i]; v=js["bufferViews"][a["bufferView"]]; t,s=CT[a["componentType"]]; k=NC[a["type"]]; return np.frombuffer(bb,"<"+t,a["count"]*k,v.get("byteOffset",0)+a.get("byteOffset",0)).reshape(-1,k)
need=json.load(open("/mnt/project-files/art/wrackline/model-needs/drover.json"))
sk=gk.skeleton(P); joints=[js["nodes"][j]["name"] for j in js["skins"][0]["joints"]]
print("joints missing:",[j["name"] for j in need["joints"] if j["name"] not in joints],"extra:",[j for j in joints if j not in [q["name"] for q in need["joints"]]],"parents ok:",all(sk["parent"][j["name"]]==j["parent"] for j in need["joints"]))
for j in need["joints"]:
    w=sk["world"][j["name"]][:3,3]
    if np.abs(w-j["at"]).max()>1e-3: print("  moved",j["name"],j["at"],"->",w.round(4).tolist())
have={}; tot=0
for nd in js["nodes"]:
    if "mesh" not in nd: continue
    m=js["meshes"][nd["mesh"]]; V=[];F=[];N=[];J=set(); mats=[]
    for p in m["primitives"]:
        A=p["attributes"]; v=acc(A["POSITION"]); f=acc(p["indices"]).reshape(-1,3).astype(int); F.append(f+sum(len(x) for x in V)); V.append(v); N.append(acc(A["NORMAL"])); J|=set(acc(A["JOINTS_0"])[:,0].tolist()); mats.append(js["materials"][p["material"]]["name"]); assert np.isfinite(acc(A["TEXCOORD_0"])).all(); uv=acc(A["TEXCOORD_0"]); assert mats[-1] in("Radiator","Status") or (uv.min()>=0 and uv.max()<=1)
    V,F,N=np.concatenate(V),np.concatenate(F),np.concatenate(N); assert np.isfinite(V).all() and np.isfinite(N).all()
    u,ix=np.unique(np.round(V,5),axis=0,return_inverse=True); g=ix.ravel()[F]; g=g[(g[:,0]!=g[:,1])&(g[:,1]!=g[:,2])&(g[:,0]!=g[:,2])]
    e=np.concatenate([g[:,[0,1]],g[:,[1,2]],g[:,[2,0]]]); d,c=np.unique(e,axis=0,return_counts=True); S={tuple(x):k for x,k in zip(d.tolist(),c.tolist())}
    bad=sum(1 for (a,b_),k in S.items() if S.get((b_,a),0)!=k)
    vol=np.einsum("ij,ij->i",V[F[:,0]],np.cross(V[F[:,1]],V[F[:,2]])).sum()/6
    fn=np.cross(V[F[:,1]]-V[F[:,0]],V[F[:,2]]-V[F[:,0]]); agree=(np.einsum("ij,ij->i",fn,N[F].sum(1))>0).mean()
    have[m["name"]]=(V,F,[joints[j] for j in J],len(F),mats); tot+=len(F)
    q=next((x for x in need["meshes"] if x["name"]==m["name"]),None)
    print(f'{m["name"]:18s} {len(F):5d} tris  {",".join(joints[j] for j in J):9s} {"" if q and [joints[j] for j in J]==q["follows"] else "JOINT?"} open {bad:3d}  vol {vol*1e3:7.2f} l  normals {agree:.3f}  box {V.min(0).round(3).tolist()} {V.max(0).round(3).tolist()}  was {q and q["box_min"]} {q and q["box_max"]} {mats}')
print("total",tot,"missing:",[x["name"] for x in need["meshes"] if x["name"] not in have],"extra:",[x for x in have if x not in [q["name"] for q in need["meshes"]]])
A=np.concatenate([v[0] for v in have.values()]); print("size",(A.max(0)-A.min(0)).round(4).tolist(),"lo",A.min(0).round(4).tolist(),"hi",A.max(0).round(4).tolist())
# ---------------------------------------------------------------- moving
def tree(names,M=None):
    V,F=[],[]; k=0
    for x in names:
        v=have[x][0]; v=v if M is None else (np.c_[v,np.ones(len(v))]@np.array(M).T)[:,:3]; V+=v.tolist(); F+=(have[x][1]+k).tolist(); k+=len(v)
    return BVHTree.FromPolygons(V,F),np.array(V)
def turn(j,a,ax): p=Vector(sk["world"][j][:3,3].tolist()); return Matrix.Translation(p)@Matrix.Rotation(math.radians(a),4,ax)@Matrix.Translation(-p)
def gap(a,V): return min(a.find_nearest(Vector(v))[3] for v in V)
body=[x for x in have if x.startswith(("body_hull","body_frame","body_arm","body_shin","part_wheel","body_steer","plate_hull","weak"))]; tur=["body_turret","plate_turret_L","plate_turret_R","part_gun","part_mast","eye_lamp"]
bt,bv=tree(body); r=[]
for a in range(0,360,10):
    for g in (0,-15,25):
        M=turn("turret",a,"Y"); t,V=tree([x for x in tur if x!="part_gun"],M); t2,V2=tree(["part_gun"],M@turn("gun",g,"X"))
        r.append((a,g,len(bt.overlap(t)) if g==0 else 0,len(bt.overlap(t2))))
print("turret touches the body at",[q for q in r if q[2] or q[3]])
t,V=tree(["body_turret","plate_turret_L","plate_turret_R"]); print("gap turret to body, level, mm",round(1000*min(gap(bt,V),gap(t,bv[(np.abs(bv[:,0])<.35)&(np.abs(bv[:,2])<.6)&(bv[:,1]>.95)])),2))
for g in (-15,-10,-5,0,5,10,15,20,25):
    t2,V2=tree(["part_gun"],turn("gun",g,"X")); ov=t2.overlap(t); k=(V2[:,2]>-.42); print("gun",g,"cuts turret:",len(ov),"mm to turret",round(1000*gap(t,V2[k]),2),"mm to mast",round(1000*gap(tree(["part_mast"])[0],V2),1),"to body",round(1000*gap(bt,V2),1))
fr,_=tree(["body_frame","body_hull","weak_vent"])
for a in (0,5,20,45,80,95): t3,V3=tree(["plate_hull_B"],turn("louvre",-a,"X")); print("louvre",a,"cuts:",len(t3.overlap(fr)),"mm",round(1000*gap(fr,V3),2),"lowest edge y",round(V3[:,1].min(),3))
for c in ("FL","RR"):
    lt,_=tree(["body_shin_"+c,"body_arm_"+c]); 
    for s in (0,10,15,20,-20):
        z=[]
        for w in (0,5,17,33): t4,V4=tree(["part_wheel_"+c],turn("steer_"+c,s,"Y")@turn("wheel_"+c,w,"X")); z.append((len(t4.overlap(lt)),round(1000*gap(lt,V4),1)))
        t5,V5=tree(["body_steer_"+c],turn("steer_"+c,s,"Y")); print("wheel",c,"steer",s,z,"axle cuts leg",len(t5.overlap(lt)))
for a in (-15,-8,8,15):
    ov=[]
    for c in ("FL","RR"):
        M=turn("arm_"+c,a,"X"); t6,V6=tree(["body_arm_"+c],M); ov.append(len(t6.overlap(tree(["body_hull","plate_hull_F","plate_hull_L","plate_hull_R"])[0])))
    print("arm swing",a,"cuts hull/plates",ov)
