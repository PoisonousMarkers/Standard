import json,struct,numpy as np,sys
f=open(sys.argv[1],'rb').read(); n=struct.unpack('<I',f[12:16])[0]; J=json.loads(f[20:20+n]); B=f[28+n:]
G=json.load(open('/mnt/project-files/art/wrackline/halyard-claude/from-gun-mods/gun_pieces.json'))
def acc(i):
    a=J['accessors'][i]; v=J['bufferViews'][a['bufferView']]; c={5126:'f4',5123:'u2',5125:'u4',5121:'u1'}[a['componentType']]; k={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
    o=v.get('byteOffset',0)+a.get('byteOffset',0); s=v.get('byteStride') or np.dtype(c).itemsize*k; r=np.frombuffer(B,np.uint8,(a['count']-1)*s+np.dtype(c).itemsize*k,o)
    return np.stack([np.frombuffer(r[i*s:i*s+np.dtype(c).itemsize*k].tobytes(),c) for i in range(a['count'])]) if s!=np.dtype(c).itemsize*k else np.frombuffer(r.tobytes(),c).reshape(-1,k)
par={c:i for i,n in enumerate(J['nodes']) for c in n.get('children',[])}
def at(i):
    p=np.array(J['nodes'][i].get('translation',[0,0,0]),float); assert 'rotation' not in J['nodes'][i] or np.allclose(J['nodes'][i]['rotation'],[0,0,0,1]); return p+(at(par[i]) if i in par else 0)
import sys as _s; _s.path[:0]=['/root/work/gk']
import bpy, gk
sk=gk.skeleton(sys.argv[1]); P={k:np.array(m)[:3,3] for k,m in sk['world'].items()}
for k,v in P.items(): print('joint',k,v.round(4).tolist())
tot=0; A={}
for m in J['meshes']:
    for p in m['primitives']:
        q=acc(p['attributes']['POSITION']); t=acc(p['indices']).size//3; tot+=t; w=acc(p['attributes']['WEIGHTS_0']); A.setdefault(m['name'],[]).append(q); assert np.allclose(w.sum(1)/w.max(),1,atol=.02)
        e=acc(p['indices']).reshape(-1,3); key=np.unique(q.round(6),axis=0,return_inverse=True)[1][e]; E={}
        for a,b in np.concatenate([key[:,[0,1]],key[:,[1,2]],key[:,[2,0]]]): E[(a,b)]=E.get((a,b),0)+1
        op=sum(1 for (a,b),c in E.items() if E.get((b,a),0)!=c); print(m['name'],t,q.min(0).round(4).tolist(),q.max(0).round(4).tolist(),'unmatched edges',op)
print('triangles',tot,'images',[(i.get('name'),J['bufferViews'][i['bufferView']]['byteLength']) for i in J['images']])
C=np.concatenate([x for v in A.values() for x in v]); print('grip to muzzle',round(P['grip'][2]-P['muzzle'][2],4),'(0.703)','frontmost',C[:,2].min().round(4),'muzzle joint',P['muzzle'][2])
print(json.dumps(G.get('standard') or G)[:900])
print('--- which connected pieces the game would swap')
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
for m in J['meshes']:
    for p in m['primitives']:
        q=acc(p['attributes']['POSITION']); e=acc(p['indices']).reshape(-1,3).astype(int); u,ix=np.unique(q.round(5),axis=0,return_inverse=True); g=ix.ravel()[e]; n_=len(u)
        c=connected_components(coo_matrix((np.ones(len(g)*2),(np.r_[g[:,0],g[:,1]],np.r_[g[:,1],g[:,2]])),shape=(n_,n_)),directed=False)[1]
        for k in range(c.max()+1):
            v=u[c==k]; mid=(v.min(0)+v.max(0))/2; hit=[s for s,d in G['HALYARD'].items() if any(all(b[0][i]<=mid[i]<=b[1][i] for i in range(3)) for b in d['standard'])]
            want={'barrel':'barrel','magazine':'magazine','sight':'sight'}.get(m['name'])
            if (hit or want) and hit!=[want]: print('  WRONG',m['name'],k,len(v),mid.round(4).tolist(),hit)
