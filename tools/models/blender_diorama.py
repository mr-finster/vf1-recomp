# Blender (4.x) script: a display scene for a stage floor with two statues in its pockets.
# Open Blender > Scripting tab > Open this file > set the paths below > Run Script, then F12.
# Pure scene setup: it imports whatever STL files you point it at.
import bpy, math, os

FLOOR = "~/Downloads/kage_stage_rect_hollow.stl"
LEFT  = "~/Downloads/pai_statue_on_base.stl"     # 100% statue files; scaled to 70% below
RIGHT = "~/Downloads/kage_statue_on_base.stl"
SCALE = 0.7
# pocket centres on the rectangle floor (mm) and the pocket floor height (mm)
POCKETS = [(65.7, 65.7), (164.3, 65.7)]
POCKET_Z = 18.2

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE"
sc.unit_settings.scale_length = 0.001; sc.unit_settings.length_unit = "MILLIMETERS"
sc.render.resolution_x, sc.render.resolution_y = 1920, 1080
sc.view_settings.view_transform = "AgX" if "AgX" in [v.identifier for v in bpy.types.ColorManagedViewSettings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
ee = sc.eevee
for attr, val in (("use_gtao", True), ("use_soft_shadows", True), ("use_raytracing", True), ("taa_render_samples", 128)):
    if hasattr(ee, attr): setattr(ee, attr, val)

def imp(path):
    path = os.path.expanduser(path)
    if hasattr(bpy.ops.wm, "stl_import"): bpy.ops.wm.stl_import(filepath=path)
    else: bpy.ops.import_mesh.stl(filepath=path)
    ob = bpy.context.selected_objects[0]
    bpy.ops.object.shade_flat()
    return ob

def mat(name, rgb, rough=0.75):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*rgb, 1); b.inputs["Roughness"].default_value = rough
    return m

matte_white = mat("PLA Matte White", (0.80, 0.79, 0.76))
stone = mat("PLA Matte Charcoal", (0.08, 0.08, 0.085))

floor = imp(FLOOR); floor.data.materials.append(stone)
for path, (x, y) in zip((LEFT, RIGHT), POCKETS):
    ob = imp(path); ob.data.materials.append(matte_white)
    ob.scale = (SCALE,) * 3
    bpy.context.view_layer.update()
    # centre the base on the pocket, its bottom on the pocket floor
    bb = [ob.matrix_world @ __import__("mathutils").Vector(c) for c in ob.bound_box]
    zmin = min(v.z for v in bb)
    base = [v for v in bb if v.z < zmin + 1]
    cx = (min(v.x for v in base) + max(v.x for v in base)) / 2
    cy = (min(v.y for v in base) + max(v.y for v in base)) / 2
    ob.location.x += x - cx; ob.location.y += y - cy; ob.location.z += POCKET_Z - zmin

# a seamless backdrop
bpy.ops.mesh.primitive_plane_add(size=2000, location=(115, 400, 0))
bd = bpy.context.object; bd.data.materials.append(mat("Backdrop", (0.55, 0.56, 0.6), 0.9))
bpy.ops.object.modifier_add(type="SOLIDIFY")
bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.object.mode_set(mode="OBJECT")
bpy.ops.mesh.primitive_plane_add(size=2000, location=(115, 900, 500), rotation=(math.radians(90), 0, 0))
bpy.context.object.data.materials.append(bd.data.materials[0])

def light(kind, loc, energy, size, color=(1, 1, 1)):
    bpy.ops.object.light_add(type=kind, location=loc)
    L = bpy.context.object; L.data.energy = energy; L.data.color = color
    if kind == "AREA": L.data.size = size
    L.rotation_euler = (0, 0, 0)
    c = L.constraints.new("TRACK_TO"); c.target = floor; c.track_axis = "TRACK_NEGATIVE_Z"; c.up_axis = "UP_Y"
light("AREA", (-150, -250, 350), 4e6, 400, (1.0, 0.95, 0.88))   # key
light("AREA", (400, -150, 200), 1.2e6, 300, (0.85, 0.9, 1.0))  # fill
light("AREA", (115, 350, 300), 2.5e6, 250)                     # rim

bpy.ops.object.camera_add(location=(115, -330, 230))
cam = bpy.context.object; cam.data.lens = 70; sc.camera = cam
t = cam.constraints.new("TRACK_TO"); t.track_axis = "TRACK_NEGATIVE_Z"; t.up_axis = "UP_Y"
bpy.ops.object.empty_add(location=(115, 65, 60)); t.target = bpy.context.object
cam.data.dof.use_dof = True; cam.data.dof.focus_object = bpy.context.object; cam.data.dof.aperture_fstop = 5.6

w = bpy.data.worlds.new("World"); w.use_nodes = True
w.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.3; sc.world = w
print("Scene ready: press F12 to render")
