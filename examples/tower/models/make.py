# SPDX-License-Identifier: MPL-2.0
"""Builds the two towers, the enemy and the bullet. The original game bought its towers, so these are new.

    blender --background --factory-startup --python examples/tower/models/make.py
"""
import math
import os

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
bpy.ops.wm.read_factory_settings(use_empty=True)


def paint(name, rgb):
    """`rgb` is the colour as seen on a screen."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    linear = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in rgb]
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*linear, 1)
    return m


CREAM, SAND, INK = paint("cream", (0.98, 0.93, 0.84)), paint("sand", (0.93, 0.64, 0.40)), paint("ink", (0.23, 0.22, 0.35))
PINK, SKY, GOLD = paint("pink", (0.93, 0.36, 0.55)), paint("sky", (0.45, 0.72, 0.80)), paint("gold", (0.89, 0.89, 0.32))
WHITE = paint("white", (0.93, 0.90, 0.93))
parts = []


def add(material, smooth=False, bevel=0.0):
    o = bpy.context.object
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    o.data.materials.append(material)
    if bevel:
        b = o.modifiers.new("edge", "BEVEL")
        b.width, b.segments, b.limit_method = bevel, 2, "ANGLE"
    for face in o.data.polygons:
        face.use_smooth = smooth
    parts.append(o)


def disc(material, radius, top, low, high, sides=12, bevel=0.05):
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=radius, radius2=top, depth=high - low, location=(0, 0, (low + high) / 2), rotation=(0, 0, math.pi / sides))
    add(material, bevel=bevel)


def box(material, at, size, bevel=0.06):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at, scale=size)
    add(material, bevel=bevel)


def pipe(material, x, z, start, end, radius, sides=10):
    """Points to the front, which is -y in Blender and +z in the engine."""
    bpy.ops.mesh.primitive_cylinder_add(vertices=sides, radius=radius, depth=end - start, location=(x, -(start + end) / 2, z), rotation=(math.pi / 2, 0, 0))
    add(material, bevel=0.03)


def save(name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.convert(target="MESH")
    bpy.ops.object.join()
    o = bpy.context.object
    bpy.context.scene.cursor.location = (0, 0, 0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    bpy.ops.export_scene.gltf(filepath=os.path.join(HERE, name + ".glb"), export_format="GLB", use_selection=True, export_yup=True, export_texcoords=False)
    bpy.data.objects.remove(o)
    parts.clear()


# The quick tower: slim, with one long barrel.
disc(CREAM, 1.45, 1.35, 0.0, 0.35)
disc(SAND, 0.95, 0.70, 0.35, 1.95)
disc(INK, 0.86, 0.86, 1.95, 2.15)
save("quick_base")
disc(PINK, 0.78, 0.62, 2.15, 3.05)
disc(CREAM, 0.40, 0.20, 3.05, 3.30)
pipe(INK, 0, 2.6, 0.5, 2.1, 0.17)
pipe(CREAM, 0, 2.6, 2.0, 2.3, 0.24)
save("quick_head")

# The slow tower: broad, with two short barrels.
disc(CREAM, 1.60, 1.50, 0.0, 0.35, 8)
disc(SKY, 1.25, 1.10, 0.35, 1.75, 8)
disc(INK, 1.18, 1.18, 1.75, 1.98, 8)
save("slow_base")
box(GOLD, (0, 0.15, 2.60), (1.75, 1.55, 1.10), 0.16)
box(INK, (0, 0.95, 2.60), (1.0, 0.35, 0.6))
for side in (-0.42, 0.42):
    pipe(INK, side, 2.65, 0.55, 1.45, 0.27)
    pipe(CREAM, side, 2.65, 1.35, 1.6, 0.33)
save("slow_head")

# The enemy keeps the shape and size it had: a capsule 2 wide and 3 high, around its middle.
bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=1)
for v in bpy.context.object.data.vertices:
    v.co.z = v.co.z * 0.75 + (0.75 if v.co.z > 0.001 else -0.75 if v.co.z < -0.001 else 0.0)
add(GOLD, smooth=True)
for side in (-0.36, 0.36):
    for material, size, out in ((WHITE, 0.27, 0.90), (INK, 0.15, 1.08)):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=10, ring_count=6, radius=size, location=(side, -out, 0.85))
        add(material, smooth=True)
save("enemy")
bpy.ops.mesh.primitive_uv_sphere_add(segments=10, ring_count=6, radius=0.2)
add(WHITE, smooth=True)
save("bullet")
