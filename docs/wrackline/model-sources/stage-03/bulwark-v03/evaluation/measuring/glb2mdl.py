"""GLB -> flat .mdl for an.cpp.  python3 -I glb2mdl.py in.glb out.mdl"""
import json,struct,sys
import numpy as np
def write(path,joints,meshes):
    """meshes: list of (name,pos Nx3,tri Mx3,joint idx Nx4,weights Nx4)"""
    with open(path,'wb') as o:
        s=lambda t:o.write(struct.pack('<I',len(t.encode()))+t.encode())
        o.write(b'BMDL'+struct.pack('<II',len(joints),len(meshes)))
        for j in joints:s(j)
        for n,p,f,ji,w in meshes:
            f=np.asarray(f,int);p=np.asarray(p,'<f4');sh,open_=shells(p,f)
            if open_:print('WARNING',n,open_,'open/unpaired edges: inside test is unreliable for this mesh')
            o_=np.argsort(sh,kind='stable');f=f[o_];sh=sh[o_]
            s(n);o.write(struct.pack('<II',len(p),len(f)))
            o.write(p.tobytes()+np.asarray(ji,'<i4').tobytes()+np.asarray(w,'<f4').tobytes()+f.astype('<i4').tobytes()+sh.astype('<i4').tobytes())
def shells(p,f):
    """connected shells after welding equal positions; also counts edges with no opposite partner"""
    u,inv=np.unique(np.round(p.astype(float),5),axis=0,return_inverse=True);W=inv.ravel()[f]
    par=list(range(len(u)))
    def fd(x):
        while par[x]!=x:par[x]=par[par[x]];x=par[x]
        return x
    for a,b,c in W:par[fd(a)]=fd(b);par[fd(b)]=fd(c)
    ids={};out=np.array([ids.setdefault(fd(t[0]),len(ids)) for t in W])
    e={}
    for a,b,c in W:
        if a==b or b==c or a==c:continue
        for x,y in((a,b),(b,c),(c,a)):e[(x,y)]=e.get((x,y),0)+1
    return out,sum(1 for (x,y),k in e.items() if e.get((y,x),0)!=k)
def load(path):
    b=open(path,'rb').read();assert b[:4]==b'glTF'
    n=struct.unpack_from('<I',b,12)[0];g=json.loads(b[20:20+n]);base=28+n
    def rd(i):
        a=g['accessors'][i];v=g['bufferViews'][a['bufferView']];assert 'byteStride' not in v and 'sparse' not in a
        t={5126:'<f4',5121:'u1',5123:'<u2',5125:'<u4'}[a['componentType']];c=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4,MAT4=16)[a['type']]
        r=np.frombuffer(b,t,a['count']*c,base+v.get('byteOffset',0)+a.get('byteOffset',0)).reshape(-1,c)
        return r/np.iinfo(t).max if a.get('normalized') else r
    assert len(g['skins'])==1
    out=[]
    for m in g['meshes']:
        P,F,J,W,o=[],[],[],[],0
        for pr in m['primitives']:
            assert pr.get('mode',4)==4
            a=pr['attributes'];p=rd(a['POSITION']);P.append(p);F.append(rd(pr['indices']).reshape(-1,3).astype(int)+o);o+=len(p)
            J.append(rd(a['JOINTS_0']));W.append(rd(a['WEIGHTS_0']))
        W=np.vstack(W).astype(float);W/=W.sum(1,keepdims=True)
        out.append((m['name'],np.vstack(P),np.vstack(F),np.vstack(J).astype(int),W))
    return [g['nodes'][j]['name'] for j in g['skins'][0]['joints']],out
if __name__=='__main__':
    j,m=load(sys.argv[1]);write(sys.argv[2],j,m);print(sys.argv[2],len(j),'joints',len(m),'meshes',sum(len(x[2]) for x in m),'triangles')
