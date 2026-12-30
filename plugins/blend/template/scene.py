# Scène de départ des .blend écrits par VLCAD : vide, en mètres, avec un modèle de chaque élément (objet, maillage,
# matière, collection) que le plugin recopie. À lancer avec Blender 4.0 :
#   blender -b --factory-startup -P scene.py -- scene.blend && python3 pack.py scene.blend ../Template.cpp
import bpy, sys

bpy.ops.wm.read_factory_settings(use_empty=True)
unit = bpy.context.scene.unit_settings
unit.system, unit.length_unit = 'METRIC', 'ADAPTIVE'
mesh = bpy.data.meshes.new('proto')
mesh.from_pydata([(0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1)], [], [(0, 1, 2), (0, 3, 1)])   # deux faces, deux matières
for p in mesh.polygons:
    p.use_smooth = True
mesh.edges[0].use_edge_sharp = True
mat = bpy.data.materials.new('proto')
mat.use_nodes = True
bsdf = mat.node_tree.nodes['Principled BSDF']
bsdf.inputs['Base Color'].default_value = (0.123, 0.234, 0.345, 1)   # valeurs repérées puis remplacées par le plugin
bsdf.inputs['Roughness'].default_value = 0.6111
bsdf.inputs['Metallic'].default_value = 0.4111
bsdf.inputs['Alpha'].default_value = 0.8111
bsdf.inputs['Coat Weight'].default_value = 0.1111
bsdf.inputs['Coat Roughness'].default_value = 0.05
obj = bpy.data.objects.new('proto', mesh)
for i in range(2):
    mesh.materials.append(None)
    obj.material_slots[i].link = 'OBJECT'
    obj.material_slots[i].material = mat
mesh.polygons[1].material_index = 1
obj.rotation_mode = 'QUATERNION'
child, parent = bpy.data.collections.new('protob'), bpy.data.collections.new('proto')
parent.children.link(child)
parent.objects.link(obj)
for x in (parent, mat, obj):
    x.use_fake_user = True
bpy.ops.wm.save_as_mainfile(filepath=sys.argv[-1], compress=False, check_existing=False)
