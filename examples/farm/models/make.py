# SPDX-License-Identifier: MPL-2.0
"""Builds the tree, house, ground and crate models from scratch, with painted pictures.

    blender --background --factory-startup --python models/make.py
"""
import math
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pictures  # noqa: E402
from paint import paint  # noqa: E402

WHITE = (1, 1, 1)


def clear():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()


def wrap(mesh, size):
    """Lays a picture over each face, `size` metres wide, with its top towards the sky."""
    layer = mesh.uv_layers.active or mesh.uv_layers.new()
    for face in mesh.polygons:
        n = face.normal
        flat = abs(n.z) > 0.999
        side = (1, 0, 0) if flat else (-n.y / math.hypot(n.x, n.y), n.x / math.hypot(n.x, n.y), 0)
        up = (0, 1, 0) if flat else n.cross(side)
        for loop in face.loop_indices:
            p = mesh.vertices[mesh.loops[loop].vertex_index].co
            layer.data[loop].uv = (p.dot(side) / size, p.dot(up) / size)


def solid(name, vertices, faces, rgb, picture=None, size=1.0):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    wrap(mesh, size)
    paint(obj, name, rgb, picture=picture)
    return obj


def box(name, low, high, rgb, picture=None, size=1.0):
    (a, b, c), (x, y, z) = low, high
    v = [(a, b, c), (x, b, c), (x, y, c), (a, y, c), (a, b, z), (x, b, z), (x, y, z), (a, y, z)]
    f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    return solid(name, v, f, rgb, picture, size)


def cone(name, sides, wide, narrow, height, z, rgb, turn, picture, round_, up):
    """The picture goes `round_` times around and `up` times from bottom to top."""
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=wide, radius2=narrow, depth=height,
                                    location=(0, 0, z + height / 2), rotation=(0, 0, turn))
    mesh = bpy.context.object.data
    layer = mesh.uv_layers.active
    for face in mesh.polygons:
        middle = math.atan2(face.center.y, face.center.x)
        for loop in face.loop_indices:
            p = mesh.vertices[mesh.loops[loop].vertex_index].co
            tip = math.hypot(p.x, p.y) < 1e-4
            angle = middle if tip else middle + math.remainder(math.atan2(p.y, p.x) - middle, math.tau)
            layer.data[loop].uv = (angle / math.tau * round_, (p.z / height + 0.5) * up)
    paint(bpy.context.object, name, rgb, picture=picture)


def save(name):
    bpy.ops.export_scene.gltf(filepath=os.path.join(HERE, name), export_format="GLB", export_yup=True, export_animations=False)


clear()
needles = pictures.image("needles", pictures.needles())
cone("bark", 7, 0.20, 0.13, 0.9, 0.0, WHITE, 0, pictures.image("bark", pictures.bark()), 2, 1)
cone("leaf_low", 8, 1.05, 0.35, 1.05, 0.7, (0.24, 0.54, 0.29), 0, needles, 3, 1)
cone("leaf_mid", 8, 0.82, 0.22, 0.95, 1.4, (0.30, 0.63, 0.32), 0.4, needles, 2, 1)
cone("leaf_top", 8, 0.58, 0.0, 1.0, 2.05, (0.38, 0.73, 0.37), 0.8, needles, 2, 1)
save("tree.glb")

clear()
stone = pictures.image("stone", pictures.bricks((0.60, 0.59, 0.57), 4, 8, 0.10, 5))
plaster = pictures.image("plaster", pictures.plaster())
roof = pictures.image("roof", pictures.tiles())
door = pictures.image("door", pictures.planks((0.50, 0.32, 0.20), 6, 13))
box("stone", (-1.65, -1.35, 0), (1.65, 1.35, 0.25), WHITE, stone, 1.0)
box("wall", (-1.5, -1.2, 0.25), (1.5, 1.2, 1.9), WHITE, plaster, 1.5)
# Gable ends, then a roof with some thickness and an overhang.
solid("wall", [(-1.5, -1.2, 1.9), (-1.5, 1.2, 1.9), (-1.5, 0, 3.0), (1.5, -1.2, 1.9), (1.5, 1.2, 1.9), (1.5, 0, 3.0)],
      [(0, 2, 1), (3, 4, 5)], WHITE, plaster, 1.5)
for side in (-1, 1):
    ys = (0, side * 1.6)
    v = [(x, y, z + t) for t in (0.0, 0.16) for x in (-1.8, 1.8) for y, z in ((ys[0], 3.02), (ys[1], 1.553))]
    f = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (1, 5, 7, 3)]
    solid("roof", v, f if side > 0 else [tuple(reversed(p)) for p in f], WHITE, roof, 1.4)
box("door", (-0.32, -1.26, 0.25), (0.32, -1.15, 1.4), WHITE, door, 0.8)
for x in (-0.95, 0.95):
    box("frame", (x - 0.31, -1.23, 0.80), (x + 0.31, -1.15, 1.45), WHITE, door, 0.8)
    box("window", (x - 0.26, -1.25, 0.85), (x + 0.26, -1.15, 1.4), (0.55, 0.78, 0.90))
box("window", (-1.55, -0.3, 0.85), (-1.45, 0.3, 1.4), (0.55, 0.78, 0.90))
box("window", (1.45, -0.3, 0.85), (1.55, 0.3, 1.4), (0.55, 0.78, 0.90))
box("stone", (0.75, 0.35, 2.3), (1.15, 0.75, 3.35), WHITE, stone, 1.0)
save("house.glb")

clear()
solid("grass", [(-12, -12, 0), (12, -12, 0), (12, 12, 0), (-12, 12, 0)], [(0, 1, 2, 3)], WHITE,
      pictures.image("grass", pictures.grass()), 4.0)
save("ground.glb")

clear()
wood = pictures.image("wood", pictures.planks((0.70, 0.51, 0.33), 5, 17))
box("wood", (-0.46, -0.46, 0.04), (0.46, 0.46, 0.96), WHITE, wood, 0.92)
beam = (0.80, 0.80, 0.80)
for a in (-0.5, 0.4):
    for b in (-0.5, 0.4):
        box("beam", (a, b, 0), (a + 0.1, b + 0.1, 1), beam, wood, 0.5)
        for z in (0, 0.9):
            if a < 0:
                box("beam", (-0.4, b, z), (0.4, b + 0.1, z + 0.1), beam, wood, 0.5)
            if b < 0:
                box("beam", (a, -0.4, z), (a + 0.1, 0.4, z + 0.1), beam, wood, 0.5)
save("crate.glb")
