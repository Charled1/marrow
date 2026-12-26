# SPDX-License-Identifier: MPL-2.0
"""Builds tree.glb and house.glb from scratch.

    blender --background --factory-startup --python models/make.py
"""
import os

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))


def clear():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()


def linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def paint(obj, name, rgb):
    material = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    material.use_nodes = True
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*[linear(c) for c in rgb], 1)
    obj.data.materials.clear()
    obj.data.materials.append(material)


def solid(name, vertices, faces, rgb):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    paint(obj, name, rgb)
    return obj


def box(name, low, high, rgb):
    (a, b, c), (x, y, z) = low, high
    v = [(a, b, c), (x, b, c), (x, y, c), (a, y, c), (a, b, z), (x, b, z), (x, y, z), (a, y, z)]
    f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    return solid(name, v, f, rgb)


def cone(name, sides, wide, narrow, height, z, rgb, turn=0.0):
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=wide, radius2=narrow, depth=height,
                                    location=(0, 0, z + height / 2), rotation=(0, 0, turn))
    paint(bpy.context.object, name, rgb)


def save(name):
    bpy.ops.export_scene.gltf(filepath=os.path.join(HERE, name), export_format="GLB", export_yup=True,
                              export_animations=False, export_texcoords=False)


clear()
cone("bark", 7, 0.20, 0.13, 0.9, 0.0, (0.45, 0.31, 0.20))
cone("leaf_low", 8, 1.05, 0.35, 1.05, 0.7, (0.20, 0.45, 0.24))
cone("leaf_mid", 8, 0.82, 0.22, 0.95, 1.4, (0.25, 0.53, 0.27), 0.4)
cone("leaf_top", 8, 0.58, 0.0, 1.0, 2.05, (0.32, 0.62, 0.31), 0.8)
save("tree.glb")

clear()
box("stone", (-1.65, -1.35, 0), (1.65, 1.35, 0.25), (0.55, 0.54, 0.52))
box("wall", (-1.5, -1.2, 0.25), (1.5, 1.2, 1.9), (0.93, 0.87, 0.74))
# Gable ends, then a roof with some thickness and an overhang.
solid("wall_gable", [(-1.5, -1.2, 1.9), (-1.5, 1.2, 1.9), (-1.5, 0, 3.0), (1.5, -1.2, 1.9), (1.5, 1.2, 1.9), (1.5, 0, 3.0)],
      [(0, 2, 1), (3, 4, 5)], (0.93, 0.87, 0.74))
for side in (-1, 1):
    ys = (0, side * 1.6)
    v = [(x, y, z + t) for t in (0.0, 0.16) for x in (-1.8, 1.8) for y, z in ((ys[0], 3.02), (ys[1], 1.553))]
    f = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (1, 5, 7, 3)]
    solid("roof", v, f if side > 0 else [tuple(reversed(p)) for p in f], (0.76, 0.33, 0.24))
box("door", (-0.32, -1.26, 0.25), (0.32, -1.15, 1.4), (0.42, 0.27, 0.17))
for x in (-0.95, 0.95):
    box("window", (x - 0.26, -1.25, 0.85), (x + 0.26, -1.15, 1.4), (0.55, 0.78, 0.90))
box("window", (-1.55, -0.3, 0.85), (-1.45, 0.3, 1.4), (0.55, 0.78, 0.90))
box("window", (1.45, -0.3, 0.85), (1.55, 0.3, 1.4), (0.55, 0.78, 0.90))
box("stone", (0.75, 0.35, 2.3), (1.15, 0.75, 3.35), (0.55, 0.54, 0.52))
save("house.glb")
