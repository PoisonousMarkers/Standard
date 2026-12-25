"""python3 check.py GLB: reads the finished file again"""
import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__))]
import json,struct,math,numpy as np,bpy
from mathutils import Matrix,Vector
from mathutils.bvhtree import BVHTree
import gk
P=sys.argv[1]; NEED=sys.argv[2]; b=open(P,"rb").read(); n=struct.unpack("<I",b[12:16])[0]; js=json.loads(b[20:20+n]); bb=b[28+n:]
CT={5126:("f4",4),5123:("u2",2),5125:("u4",4),5121:("u1",1)}; NC=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4,MAT4=16)
def acc(i):
    a=js["accessors"][i]; v=js["bufferViews"][a["bufferView"]]; t,s=CT[a["componentType"]]; k=NC[a["type"]]; return np.frombuffer(bb,"<"+t,a["count"]*k,v.get("byteOffset",0)+a.get("byteOffset",0)).reshape(-1,k)
need=json.load(open(f"/mnt/project-files/art/wrackline/model-needs/{NEED}.json")); sk=gk.skeleton(P); joints=[js["nodes"][j]["name"] for j in js["skins"][0]["joints"]]
print("X joints missing",[j["name"] for j in need["joints"] if j["name"] not in joints],"extra",[j for j in joints if j not in [q["name"] for q in need["joints"]]],"parents ok",all(sk["parent"][j["name"]]==j["parent"] for j in need["joints"]))
for j in need["joints"]:
    w=sk["world"][j["name"]][:3,3]
    if np.abs(w-j["at"]).max()>1e-3: print("X moved",j["name"],j["at"],"->",w.round(4).tolist())
have={}; tot=0; TIE={}
for nd in js["nodes"]:
    if "mesh" not in nd: continue
    m=js["meshes"][nd["mesh"]]; V,F,N,J,mats=[],[],[],set(),[]
    for p in m["primitives"]:
        A=p["attributes"]; v=acc(A["POSITION"]); f=acc(p["indices"]).reshape(-1,3).astype(int); F.append(f+sum(map(len,V))); V.append(v); N.append(acc(A["NORMAL"])); w_=acc(A["WEIGHTS_0"]); assert np.allclose(w_.sum(1),1,atol=1e-4); J|=set(acc(A["JOINTS_0"])[:,0].tolist()); TIE.setdefault(m["name"],[]).append(w_[:,1]); mats.append(js["materials"][p["material"]]["name"]); u=acc(A["TEXCOORD_0"]); assert np.isfinite(u).all() and u.min()>-.001 and u.max()<1.001
    V,F,N=map(np.concatenate,(V,F,N)); assert np.isfinite(V).all() and np.isfinite(N).all()
    fn=np.cross(V[F[:,1]]-V[F[:,0]],V[F[:,2]]-V[F[:,0]]); agree=(np.einsum("ij,ij->i",fn,N[F].sum(1))>0).mean(); have[m["name"]]=(V,F); tot+=len(F)
    q=next((x for x in need["meshes"] if x["name"]==m["name"]),None)
    print("X",f'{m["name"]:18s}{len(F):6d}',[joints[j] for j in J],"" if q and [joints[j] for j in J]==q["follows"] else "JOINT?","normals",round(agree,3),V.min(0).round(3).tolist(),V.max(0).round(3).tolist(),"was",q and q["box_min"],q and q["box_max"],mats)
print("X total",tot,"missing",[x["name"] for x in need["meshes"] if x["name"] not in have],"extra",[x for x in have if x not in [q["name"] for q in need["meshes"]]])
A=np.concatenate([v[0] for v in have.values()]); print("X size",np.ptp(A,axis=0).round(4).tolist(),A.min(0).round(4).tolist(),A.max(0).round(4).tolist())
def tree(names,M=None):
    V,F=[],[]; k=0
    for x in names:
        v=have[x][0]; v=v if M is None else (np.c_[v,np.ones(len(v))]@np.array(M).T)[:,:3]; V+=v.tolist(); F+=(have[x][1]+k).tolist(); k+=len(v)
    return BVHTree.FromPolygons(V,F),np.array(V)
def turn(j,a,ax): p=Vector(sk["world"][j][:3,3].tolist()); return Matrix.Translation(p)@Matrix.Rotation(math.radians(a),4,ax)@Matrix.Translation(-p)
def gap(t,V): return min(t.find_nearest(Vector(v))[3] for v in V)
