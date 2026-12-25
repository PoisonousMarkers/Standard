"""Writes the player and its gear as .glb with the new texture places and pictures. Nothing else in the files changes.

    build(R, set id, folder)            pictures inside, one file each: for looking at anywhere
    build(R, None, folder, inside=False)  for the game: pictures beside the models, named by address
"""
import bpy,json,struct,pickle,os,sys,numpy as np
M='/tmp/w/eng/games/wrackline/assets/models/'
prims,rects=pickle.load(open('atlas.pkl','rb'))
WHERE={p['file']:'/tmp/w/pc/orig/'+p['file']+'.glb' for p in prims}
GROUP=lambda f,m:'gear' if f!='wracker' else {'Storm cloth':'cloth','Coated hardware':'hard'}.get(m)
def build(R,sid,folder,inside=True,files=None,ext='png',src=None,uri=None):
    src=src or f'out/{R}';os.makedirs(folder,exist_ok=True)
    for f in files or WHERE:
        d=open(WHERE[f],'rb').read();n=struct.unpack('<I',d[12:16])[0];j=json.loads(d[20:20+n]);b=bytearray(d[28+n:])
        gone={i['bufferView'] for i in j.get('images',[]) if 'bufferView' in i};c=bytearray();move={}  # the old picture goes
        for i,v in enumerate(j['bufferViews']):
            if i in gone: continue
            while len(c)%4: c.append(0)
            o=v.get('byteOffset',0);move[i]=len(move);v['byteOffset']=len(c);c.extend(b[o:o+v['byteLength']])
        j['bufferViews']=[v for i,v in enumerate(j['bufferViews']) if i not in gone];b=c
        for a in j['accessors']: a['bufferView']=move[a['bufferView']]
        for mi,m in enumerate(j['meshes']):
            for k,q in enumerate(m['primitives']):
                p=next(p for p in prims if p['file']==f and p['mesh']==m['name'] and p['k']==k)
                if p['group'] is None: continue
                v=j['bufferViews'][j['accessors'][q['attributes']['TEXCOORD_0']]['bufferView']];a=j['accessors'][q['attributes']['TEXCOORD_0']];assert 'byteStride' not in v
                o=v.get('byteOffset',0)+a.get('byteOffset',0);x=p['nu'].astype('<f4');b[o:o+x.nbytes]=x.tobytes()
                if 'min' in a: a['min'],a['max']=x.min(0).tolist(),x.max(0).tolist()
        j['images'],j['textures'],at=[],[],{}
        j['samplers']=[dict(magFilter=9729,minFilter=9987,wrapS=33071,wrapT=33071)]
        def tex(g,kind):
            if (g,kind) not in at:
                e='png' if kind=='normal' else ext
                path=f'{src}/{sid}/{g}.{ext}' if kind=='colour' else f'{src}/shared/{g}_{kind}.{e}'
                if inside:
                    raw=open(path,'rb').read()
                    while len(b)%4: b.append(0)
                    j['bufferViews'].append(dict(buffer=0,byteOffset=len(b),byteLength=len(raw)));b.extend(raw)
                    im=dict(name=f'{g}_{kind}',mimeType='image/png' if path.endswith('png') else 'image/jpeg',bufferView=len(j['bufferViews'])-1)
                else: im=dict(name=f'{g}_{kind}',uri=uri(g,kind,e))
                j['images'].append(im);j['textures'].append(dict(sampler=0,source=len(j['images'])-1));at[g,kind]=len(j['textures'])-1
            return at[g,kind]
        for m in j['materials']:
            g=GROUP(f,m['name'])
            if g is None: continue
            pbr=m.setdefault('pbrMetallicRoughness',{});pbr.update(baseColorFactor=[1,1,1,1],metallicFactor=1,roughnessFactor=1,baseColorTexture=dict(index=tex(g,'colour')),metallicRoughnessTexture=dict(index=tex(g,'orm')))
            m['normalTexture']=dict(index=tex(g,'normal'));m['occlusionTexture']=dict(index=tex(g,'orm'))
        while len(b)%4: b.append(0)
        j['buffers'][0]=dict(byteLength=len(b));js=json.dumps(j,separators=(',',':')).encode();js+=b' '*(-len(js)%4)
        open(f'{folder}/{f}.glb','wb').write(struct.pack('<III',0x46546C67,2,28+len(js)+len(b))+struct.pack('<II',len(js),0x4E4F534A)+js+struct.pack('<II',len(b),0x004E4942)+b)
if __name__=='__main__':
    from sets import SETS
    R=int(sys.argv[1])
    for C in SETS:
        if len(sys.argv)<3 or C['id'] in sys.argv[2:]: build(R,C['id'],f'glb/{R}/{C["id"]}')
