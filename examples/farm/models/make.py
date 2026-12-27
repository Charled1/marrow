# SPDX-License-Identifier: MPL-2.0
"""Builds the tree, house, ground, crate, lamp and fire models from scratch, with painted pictures.

    blender --background --factory-startup --python models/make.py
"""
import math
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pictures  # noqa: E402
from paint import paint  # noqa: E402

WHITE = (1, 1, 1)
LIT = (1.0, 0.74, 0.38)  # a window or lamp at night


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


def solid(name, vertices, faces, rgb, picture=None, size=1.0, glow=None):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    wrap(mesh, size)
    paint(obj, name, rgb, picture=picture, glow=glow)
    return obj


def box(name, low, high, rgb, picture=None, size=1.0, glow=None):
    (a, b, c), (x, y, z) = low, high
    v = [(a, b, c), (x, b, c), (x, y, c), (a, y, c), (a, b, z), (x, b, z), (x, y, z), (a, y, z)]
    f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    return solid(name, v, f, rgb, picture, size, glow)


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
bark = pictures.image("bark", pictures.bark())
cone("bark", 7, 0.20, 0.13, 0.9, 0.0, WHITE, 0, bark, 2, 1)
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
    box("window", (x - 0.26, -1.25, 0.85), (x + 0.26, -1.15, 1.4), (0.55, 0.78, 0.90), glow=LIT)
box("window", (-1.55, -0.3, 0.85), (-1.45, 0.3, 1.4), (0.55, 0.78, 0.90), glow=LIT)
box("window", (1.45, -0.3, 0.85), (1.55, 0.3, 1.4), (0.55, 0.78, 0.90), glow=LIT)
box("stone", (0.75, 0.35, 2.3), (1.15, 0.75, 3.35), WHITE, stone, 1.0)
save("house.glb")

# The ground: level where something stands, a little uneven around that, and hills on every side.
clear()
SIDE, CELL = 65, 0.625  # as in core/land.blood
soft = lambda x: x * x * (3 - 2 * x)
part = lambda x, low, high: soft(np.clip((x - low) / (high - low), 0, 1))
x, z = np.meshgrid((np.arange(SIDE) - 32) * CELL, (np.arange(SIDE) - 32) * CELL)


def waves(size, seed):
    """Smooth chance numbers from -1 to 1 that change every `size` metres."""
    points = np.random.default_rng(seed).uniform(-1, 1, (64, 64))
    u, v = x / size + 32, z / size + 32
    i, k = u.astype(int), v.astype(int)
    u, v = soft(u - i), soft(v - k)
    return (points[k, i] * (1 - u) + points[k, i + 1] * u) * (1 - v) + (points[k + 1, i] * (1 - u) + points[k + 1, i + 1] * u) * v


away = np.hypot(x, z)
high = 0.22 * waves(3.5, 1) + 0.12
for at_x, at_z, near in [(0, -1, 3.0), (1.6, 8.4, 2.0), (-2.6, 9.0, 0.8), (0.6, 3.4, 0.6), (2.9, 3.4, 0.9), (-2.9, 2.8, 0.8), (6.3, 7.8, 1.0)]:
    high = high * part(np.hypot(x - at_x, z - at_z), near, near + 1.8)
high = high + part(away, 10.5, 20) * (3.0 + 1.5 * waves(7, 2)) + 2.2 * part(5.5 - np.hypot(x + 13, z - 1), 0, 5.5) + 0.25 * part(away, 12, 16) * waves(2.5, 3)
high = np.round(high, 3)

mesh = bpy.data.meshes.new("ground")
faces = []
for k in range(SIDE - 1):
    for i in range(SIDE - 1):
        a = k * SIDE + i
        # Both share the line from a to its far corner; the game reads the heights the same way.
        faces += [(a, a + SIDE + 1, a + 1), (a, a + SIDE, a + SIDE + 1)]
points = [(a, -b, c) for a, b, c in zip(x.ravel().tolist(), z.ravel().tolist(), high.ravel().tolist())]
# Past the edge it goes on into the haze, where nobody can walk.
last = SIDE - 1
rim = [i for i in range(last)] + [k * SIDE + last for k in range(last)] + [last * SIDE + i for i in range(last, 0, -1)] + [k * SIDE for k in range(last, 0, -1)]
for n, a in enumerate(rim):
    b, out = rim[(n + 1) % len(rim)], SIDE * SIDE + n
    faces += [(a, b, out), (b, SIDE * SIDE + (n + 1) % len(rim), out)]
points += [(points[a][0] * 3.2, points[a][1] * 3.2, points[a][2]) for a in rim]
mesh.from_pydata(points, [], faces)
mesh.shade_smooth()
ground = bpy.data.objects.new("ground", mesh)
bpy.context.collection.objects.link(ground)
layer = mesh.uv_layers.new()
for loop in mesh.loops:
    p = mesh.vertices[loop.vertex_index].co
    layer.data[loop.index].uv = (p.x / 4, p.y / 4)
paint(ground, "grass", WHITE, picture=pictures.image("grass", pictures.grass()))
save("ground.glb")
rows = "".join("       " + "".join(f" {v + 0.0:.3f}," for v in row) + "\n" for row in high.tolist())
with open(os.path.join(HERE, "..", "land.blood"), "w", encoding="utf-8", newline="\n") as f:
    f.write(f"""// SPDX-License-Identifier: MPL-2.0
/// The shape of the ground. Made by models/make.py together with ground.glb; change it there.
namespace farm.land;

pub const LAND: engine.land.Land = engine.land.Land {{
    x: 0.0, z: 0.0, cell: {CELL},
    heights: [
{rows}    ],
}}
""")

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

clear()
iron = (0.20, 0.22, 0.25)
box("iron", (-0.14, -0.14, 0), (0.14, 0.14, 0.16), iron)
box("iron", (-0.045, -0.045, 0.16), (0.045, 0.045, 1.86), iron)
box("iron", (-0.15, -0.15, 1.86), (0.15, 0.15, 1.91), iron)
box("bulb", (-0.10, -0.10, 1.91), (0.10, 0.10, 2.20), (0.93, 0.90, 0.80), glow=(1.0, 0.86, 0.56))
for a in (-0.13, 0.10):
    for b in (-0.13, 0.10):
        box("iron", (a, b, 1.91), (a + 0.03, b + 0.03, 2.20), iron)
solid("iron", [(-0.20, -0.20, 2.20), (0.20, -0.20, 2.20), (0.20, 0.20, 2.20), (-0.20, 0.20, 2.20), (0, 0, 2.40)],
      [(0, 3, 2, 1), (0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], iron)
save("lamp.glb")

clear()
for i in range(9):
    a = math.tau * i / 9
    x, y, w, h = math.cos(a) * 0.52, math.sin(a) * 0.52, 0.13 + 0.03 * (i % 3), 0.16 + 0.04 * (i % 2)
    low = [(x + math.cos(i + k * math.tau / 5) * w, y + math.sin(i + k * math.tau / 5) * w, 0) for k in range(5)]
    top = [(x + (p - x) * 0.6, y + (q - y) * 0.6, h) for p, q, _ in low]
    solid("stones", low + top, [(k, (k + 1) % 5, 5 + (k + 1) % 5, 5 + k) for k in range(5)] + [(5, 6, 7, 8, 9)], (0.58, 0.57, 0.55))
solid("embers", [(math.cos(math.tau * k / 9) * 0.42, math.sin(math.tau * k / 9) * 0.42, 0.03) for k in range(9)], [tuple(range(9))],
      (0.16, 0.12, 0.10), glow=(0.62, 0.20, 0.05))
for k in range(4):
    # Logs lean against each other over the middle.
    a = math.tau * k / 4 + 0.4
    c, s = math.cos(a), math.sin(a)
    ends = [[(c * r - s * u * 0.065, s * r + c * u * 0.065, z + v * 0.065) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for r, z in ((0.42, 0.08), (0.04, 0.42))]
    solid("log", ends[0] + ends[1], [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)],
          WHITE, bark, 0.5)
save("fire.glb")
