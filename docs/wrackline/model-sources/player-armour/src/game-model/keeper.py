"""Flat slider over the join at the back of the belt"""
import bpy, bmesh
from mathutils import Matrix, Vector
def make(name, seg, size=(.040, .011, .074), at=(0, .1155, 1.046), r=.0028):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1); bmesh.ops.scale(bm, vec=size, verts=bm.verts)
    bmesh.ops.bevel(bm, geom=bm.edges[:], offset=r, segments=seg, profile=.5, affect="EDGES", clamp_overlap=True); bmesh.ops.triangulate(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name); bmesh.ops.translate(bm, vec=at, verts=bm.verts); bm.to_mesh(me); bm.free(); o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o); me.shade_smooth(); return o
