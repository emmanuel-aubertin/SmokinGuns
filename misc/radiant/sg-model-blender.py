"""Blender's side of "sg2-add.py model": a glTF model as one light .obj.

  blender --background --factory-startup --python sg-model-blender.py -- \
      <in.gltf> <out.obj> <shader> <units per metre> <triangles>

The model's meshes are joined, decimated when they have more triangles than
asked, and written with one material, named as the game's shader. The .obj
keeps glTF's axes (Y up), which is how q3map2 and Radiant read an .obj.
"""

import sys

import bpy

src, out, shader, scale, target = sys.argv[sys.argv.index("--") + 1:]
scale, target = float(scale), int(target)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
if not meshes:
    sys.exit("no mesh in " + src)
bpy.ops.object.select_all(action="DESELECT")
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = meshes[0]
if len(meshes) > 1:
    bpy.ops.object.join()
obj = bpy.context.view_layer.objects.active
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def triangles():
    return sum(len(p.vertices) - 2 for p in obj.data.polygons)


before = triangles()
if before > target:
    mod = obj.modifiers.new("decimate", "DECIMATE")
    mod.ratio = target / before
    mod.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=mod.name)

obj.data.materials.clear()
obj.data.materials.append(bpy.data.materials.new(shader))

bpy.ops.wm.obj_export(filepath=out, export_selected_objects=True,
                      forward_axis="NEGATIVE_Z", up_axis="Y", global_scale=scale,
                      export_materials=True, export_triangulated_mesh=True,
                      export_normals=True, export_uv=True)
lo = [min(v.co[a] for v in obj.data.vertices) * scale for a in range(3)]
hi = [max(v.co[a] for v in obj.data.vertices) * scale for a in range(3)]
print("SG-MODEL %d %d %s" % (before, triangles(),
                             " ".join("%.0f" % (hi[a] - lo[a]) for a in range(3))))
