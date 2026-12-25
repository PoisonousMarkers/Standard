"""gk with: several materials for one piece (rows with the same name), and glow that takes its light and dark from the sheet."""
import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__))]
import bpy, gk
_s=open(gk.__file__).read()
def _r(a,b):
    global _s; assert a in _s,a; _s=_s.replace(a,b)
_r('''        js["meshes"].append(dict(name=pname, primitives=[dict(attributes=dict(''','''        prim=(dict(attributes=dict(''')
_r('''34963), material=mats[key])]))
        js["nodes"].append(dict(name=pname, mesh=len(js["meshes"]) - 1, skin=0))
        roots.append(len(js["nodes"]) - 1)''','''34963), material=mats[key]))
        if js["meshes"] and js["meshes"][-1]["name"] == pname:
            js["meshes"][-1]["primitives"].append(prim)
        else:
            js["meshes"].append(dict(name=pname, primitives=[prim]))
            js["nodes"].append(dict(name=pname, mesh=len(js["meshes"]) - 1, skin=0))
            roots.append(len(js["nodes"]) - 1)''')
_r('''        js["extensionsUsed"] = ["KHR_materials_emissive_strength"]''','''        if g.get("tex"): js["materials"][-1]["emissiveTexture"]=dict(index=0); js["materials"][-1]["pbrMetallicRoughness"]["baseColorTexture"]=dict(index=0)
        js["extensionsUsed"] = ["KHR_materials_emissive_strength"]''')
_r('Matrix.Translation((i * apart, 0, 0))','Matrix.Translation((0, i * apart, 0))')
_r('''    for k, g in (glow or {}).items():''','''    if len(js["textures"])>3:
        mats["sheet2"]=len(js["materials"]); js["materials"].append(dict(name=name+"_b", pbrMetallicRoughness=dict(baseColorTexture=dict(index=3), metallicRoughnessTexture=dict(index=4), metallicFactor=1, roughnessFactor=1), occlusionTexture=dict(index=4), normalTexture=dict(index=5)))
    for k, g in (glow or {}).items():''')
_s=_s.replace('["emissiveTexture"]=dict(index=0)','["emissiveTexture"]=dict(index=g["tex"]-1)').replace('["baseColorTexture"]=dict(index=0)','["baseColorTexture"]=dict(index=g["tex"]-1)')
# a point attribute "tie" (0..1): that share of a vertex follows the joint TIE_TO instead of the piece's own joint, which stays the first one listed
TIE_TO="hull"
_r("rows = np.hstack([p, q, t]).astype(np.float32)",'''tie = np.zeros(len(me.vertices), np.float32)
        if "tie" in me.attributes: me.attributes["tie"].data.foreach_get("value", tie)
        rows = np.hstack([p, q, t, tie[vi][:, None]]).astype(np.float32)''')
_r("TEXCOORD_0=acc(rows[:, 6:].copy()","TEXCOORD_0=acc(rows[:, 6:8].copy()")
_r("        w[:, 0] = 1\n",'''        w[:, 0] = 1 - rows[:, 8]; w[:, 1] = rows[:, 8]; j[:, 1] = np.where(rows[:, 8] > 0, idx.get(TIE_TO, 0), 0)\n''')
exec(compile(_s,"gk2","exec"),globals())
def shade(n, angle=32):
    bm=bm_of(n); bmesh.ops.triangulate(bm,faces=bm.faces)
    for f in bm.faces: f.smooth=True
    for e in bm.edges: e.smooth=not(len(e.link_faces)==2 and e.calc_face_angle(0)>math.radians(angle))
    bm.to_mesh(n.data); bm.free()
    a=n.data.attributes.get("custom_normal")
    if a: n.data.attributes.remove(a)
    return n
def ready(glow):
    """Gives each painted material of the mockup two sockets that bake() reads. glow: names whose light goes on the sheet as grey."""
    for m in D.materials:
        if not m.use_nodes: continue
        nt=m.node_tree; b=next((n for n in nt.nodes if n.type=="BSDF_PRINCIPLED"),None)
        if b is None: continue
        L=nt.links.new
        def src(s): return s.links[0].from_socket if s.is_linked else None
        def mix(v,name):
            n=nt.nodes.new("ShaderNodeMix"); n.data_type="RGBA"; n.inputs[0].default_value=0; n.name=name
            (L(v,n.inputs[6]) if isinstance(v,bpy.types.NodeSocket) else setattr(n.inputs[6],"default_value",(*v,1))); m[name]=n.name
        if m.name in glow:
            s=src(b.inputs["Emission Strength"]); g=nt.nodes.new("ShaderNodeMath"); g.operation="MULTIPLY"; g.use_clamp=True; g.inputs[1].default_value=glow[m.name]
            (L(s,g.inputs[0]) if s else setattr(g.inputs[0],"default_value",1.0/glow[m.name])); mix(g.outputs[0],"col")
        else:
            s=src(b.inputs["Base Color"]); mix(s or tuple(b.inputs["Base Color"].default_value)[:3],"col")
        c=nt.nodes.new("ShaderNodeCombineColor"); c.inputs[0].default_value=1
        for i,k in ((1,"Roughness"),(2,"Metallic")):
            s=src(b.inputs[k]); (L(s,c.inputs[i]) if s else setattr(c.inputs[i],"default_value",b.inputs[k].default_value))
        mix(c.outputs[0],"orm")
        for l in list(b.inputs["Normal"].links): nt.links.remove(l)

def exposure(obs, everything, n=40, above=1.0):
    """How open each face lies on the whole machine: 0 buried, 1 free. Returns {name: array}"""
    T,_=bvh_of(everything); rng=np.random.default_rng(1); d=rng.normal(size=(n,3)); d/=np.linalg.norm(d,axis=1,keepdims=True); out={}
    for o in obs:
        e=[]
        for p in o.data.polygons:
            no=np.array(p.normal); v=[o.data.vertices[i].co for i in p.vertices]; c=p.center; k=0
            S=[c]+[c*.4+q*.6 for q in v]
            for i,x in enumerate(d):
                x=x if x@no>0 else -x
                k+=(T.ray_cast(S[i%len(S)]+Vector(no*3e-4),Vector(x),40.0)[0] is None)*(above if x[2]>.35 else 1.)
            e.append(k/n)
        out[o.name]=np.array(e)
    return out
def unwrap2(obs, size, gap, weights, cost=(3.,1.,1.5)):
    """One sheet. weights: {name: number for each face}; faces of one weight are laid out together."""
    import xatlas
    at=xatlas.Atlas(); idx=[]; A=0
    for o in obs:
        me=o.data; w=weights[o.name]; vi=np.empty(len(me.loops),np.int32); me.loops.foreach_get("vertex_index",vi); vi=vi.reshape(-1,3); co=coords(o)
        no=np.empty(len(me.vertices)*3,np.float32); me.vertices.foreach_get("normal",no); no=no.reshape(-1,3); ar=np.array([p.area for p in me.polygons])
        for v in np.unique(w):
            f=np.where(w==v)[0]; u,ix=np.unique(vi[f],return_inverse=True); at.add_mesh(co[u]*v,ix.reshape(-1,3).astype(np.uint32),no[u]); idx.append((o,f)); A+=ar[f].sum()*v*v
        while me.uv_layers: me.uv_layers.remove(me.uv_layers[0])
        me.uv_layers.new(name="uv")
    ch,po=xatlas.ChartOptions(),xatlas.PackOptions(); ch.max_cost,ch.normal_seam_weight,ch.normal_deviation_weight,ch.max_iterations=*cost,2
    po.resolution,po.padding,po.bilinear,po.bruteForce,po.create_image=size,gap,True,True,False
    dens=size*(.66/A)**.5; ok=lambda: at.atlas_count==1 and max(at.width,at.height)<=size
    def go(d,brute): po.texels_per_unit=d; po.bruteForce=brute; at.generate(ch,po); return ok()
    while not go(dens,False): dens*=.965
    for k in (1.045,1.02):
        if go(dens*k,True): dens*=k; break
    else: go(dens,False)
    used=0
    for i,(o,f) in enumerate(idx):
        vm,ix,uv=at[i]; uv=uv*[at.width/size,at.height/size]; l=o.data.uv_layers[0].uv; a=np.empty(len(o.data.loops)*2,np.float32); l.foreach_get("vector",a); a=a.reshape(-1,3,2); a[f]=uv[ix]; l.foreach_set("vector",a.ravel())
        e=uv[ix]; p,q=e[:,1]-e[:,0],e[:,2]-e[:,0]; used+=np.abs(p[:,0]*q[:,1]-p[:,1]*q[:,0]).sum()/2
    say(f"sheet used {used:.0%}, {dens/1000:.2f} pixels to the millimetre at weight 1, {at.chart_count} patches, weighted area {A:.2f} m2")
def turned(o, copies, axle, name):
    """copies of o round the axle, as one object"""
    c,a=Vector(axle[0]),Vector(axle[1]); L=[]
    for k in range(copies):
        n=dup(o,name+str(k)); n.data.transform(Matrix.Translation(c)@Matrix.Rotation(math.tau*k/copies,4,a)@Matrix.Translation(-c)); L.append(n)
    return join(L,name)
def flat_max(o, e, angle=8):
    """Every flat region gets the mean value of its faces, so that it stays one patch."""
    bm=bm_of(o); bm.faces.ensure_lookup_table(); e=np.array(e); seen=set()
    for f in bm.faces:
        if f.index in seen: continue
        S=[f]; seen.add(f.index); R_=[f.index]
        while S:
            g=S.pop()
            for ed in g.edges:
                if len(ed.link_faces)==2 and ed.calc_face_angle(0)<math.radians(angle):
                    for h in ed.link_faces:
                        if h.index not in seen: seen.add(h.index); S.append(h); R_.append(h.index)
        ar=np.array([bm.faces[i].calc_area() for i in R_]); e[R_]=(e[R_]*ar).sum()/max(ar.sum(),1e-12)
    bm.free(); return e

def halve(pics):
    """Pictures made at twice the size, brought down: soft edges instead of stairs."""
    out={}
    for k,a in pics.items():
        h,w=a.shape[:2]; b=a.reshape(h//2,2,w//2,2,3).astype(np.float32).mean((1,3))
        if k=="normal": v=b/127.5-1; v/=np.maximum(np.linalg.norm(v,axis=2,keepdims=True),1e-6); b=(v+1)*127.5
        out[k]=(b+.5).clip(0,255).astype(np.uint8)
    return out
