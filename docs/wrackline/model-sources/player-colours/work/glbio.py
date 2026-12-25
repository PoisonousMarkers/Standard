import json,struct,sys,numpy as np
T={5121:np.uint8,5123:np.uint16,5125:np.uint32,5126:np.float32};W={"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4,"MAT4":16}
def load(p):
    d=open(p,'rb').read();n=struct.unpack('<I',d[12:16])[0];j=json.loads(d[20:20+n]);b=d[28+n:]
    def rd(i):
        a=j['accessors'][i];v=j['bufferViews'][a['bufferView']];w=W[a['type']]
        return np.frombuffer(b,T[a['componentType']],a['count']*w,v.get('byteOffset',0)+a.get('byteOffset',0)).reshape(-1,w)
    return j,rd
if __name__=='__main__':
  for p in sys.argv[1:]:
    j,rd=load(p);print(p,[m.get('name') for m in j.get('materials',[])],[ (i.get('name'),i.get('uri')) for i in j.get('images',[])])
    for m in j['meshes']:
        for q in m['primitives']:
            P=rd(q['attributes']['POSITION']);I=rd(q['indices']).reshape(-1,3);U=rd(q['attributes']['TEXCOORD_0'])
            c=np.cross(P[I[:,1]]-P[I[:,0]],P[I[:,2]]-P[I[:,0]]);A=np.linalg.norm(c,axis=1).sum()/2
            e1=U[I[:,1]]-U[I[:,0]];e2=U[I[:,2]]-U[I[:,0]];Au=np.abs(e1[:,0]*e2[:,1]-e1[:,1]*e2[:,0]).sum()/2
            print('  ',m['name'],q.get('material'),list(q['attributes']),'v',len(P),'t',len(I),'area %.3f uv %.3f'%(A,Au))
