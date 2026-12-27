# SPDX-License-Identifier: MPL-2.0
"""Builds pond.glb: see-through water between stones, with lily pads and reeds cut out of a picture.

    blender --background --factory-startup --python models/make_pond.py
"""
import math
import os
import random
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from paint import paint  # noqa: E402

random.seed(3)
bpy.ops.wm.read_factory_settings(use_empty=True)
SIZE = 128
Y, X = (np.mgrid[0:SIZE, 0:SIZE] + 0.5) / SIZE * 2 - 1


def picture(name, rgb, alpha):
    image = bpy.data.images.new(name, SIZE, SIZE, alpha=True)
    # The colour goes on under the holes, or their edge would turn dark from afar.
    image.pixels.foreach_set(np.dstack([rgb, alpha[..., None]]).astype(np.float32).ravel())
    image.pack()
    return image


def pad():
    """A round leaf with a notch and pale veins."""
    r, a = np.hypot(X, Y), np.arctan2(Y, X)
    vein = np.abs(((a / math.tau * 9) % 1) - 0.5) < 0.05 / np.maximum(r, 0.15)
    light = np.where(vein, 1.18, 1.0) * (0.88 + 0.14 * r)
    rgb = np.clip(np.array([0.33, 0.60, 0.30])[None, None] * light[..., None], 0, 1)
    return picture("pad", rgb, ((r < 0.94) & ((np.abs(a) > 0.26) | (r < 0.12))) * 1.0)


def reeds():
    """Blades that grow from the bottom edge and bend, two with a brown head."""
    rgb = np.empty((SIZE, SIZE, 3))
    rgb[:] = (0.42, 0.62, 0.28)
    alpha = np.zeros((SIZE, SIZE))
    up = (Y + 1) / 2
    for i, (foot, lean, high) in enumerate([(-0.55, -0.25, 0.75), (-0.25, 0.18, 0.95), (0.05, -0.12, 0.70), (0.3, 0.22, 0.98), (0.6, 0.3, 0.68), (-0.05, 0.42, 0.55)]):
        middle = foot + lean * up ** 2
        blade = (np.abs(X - middle) < 0.075 * (1 - (up / high) ** 2 * 0.8)) & (up < high)
        alpha[blade] = 1
        rgb[blade] = np.array([0.42, 0.62, 0.28]) * (0.78 + 0.09 * i)
        if i in (1, 3):
            head = (np.abs(X - middle) < 0.085) & (up > high - 0.24) & (up < high - 0.03)
            alpha[head] = 1
            rgb[head] = (0.45, 0.29, 0.17)
    return picture("reeds", rgb, alpha)


def add(name, vertices, faces, rgb, uv=None, image=None, alpha=1.0):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    # Joined parts share one layer, so each brings it along.
    layer = mesh.uv_layers.new(name="uv")
    if uv:
        for loop in mesh.loops:
            layer.data[loop.index].uv = uv[loop.vertex_index]
    paint(obj, name, rgb)
    tree = obj.data.materials[0].node_tree
    shader = next(n for n in tree.nodes if n.type == "BSDF_PRINCIPLED")
    if alpha < 1:
        shader.inputs["Alpha"].default_value = alpha
    if image and not shader.inputs["Base Color"].is_linked:
        texture = tree.nodes.new("ShaderNodeTexImage")
        texture.image = image
        tree.links.new(texture.outputs["Color"], shader.inputs["Base Color"])
        # Rounding is how Blender's exporter is told to cut instead of blend.
        cut = tree.nodes.new("ShaderNodeMath")
        cut.operation = "ROUND"
        tree.links.new(texture.outputs["Alpha"], cut.inputs[0])
        tree.links.new(cut.outputs[0], shader.inputs["Alpha"])


def disc(name, radius, z, rgb, alpha=1.0):
    ring = [(math.cos(a) * radius, math.sin(a) * radius, z) for a in np.linspace(0, math.tau, 24, endpoint=False)]
    add(name, ring, [tuple(range(24))], rgb, alpha=alpha)


disc("mud", 1.52, 0.02, (0.36, 0.33, 0.24))
for _ in range(16):
    a, r, s = random.uniform(0, math.tau), random.uniform(0.1, 1.25), random.uniform(0.05, 0.11)
    x, y = math.cos(a) * r, math.sin(a) * r
    add("pebble", [(x + s, y, 0.02), (x, y + s, 0.02), (x - s, y, 0.02), (x, y - s, 0.02), (x, y, 0.02 + s * 0.6)],
        [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], (0.62, 0.58, 0.48))
disc("water", 1.5, 0.17, (0.22, 0.52, 0.66), 0.55)

for i in range(19):
    a = math.tau * (i + random.uniform(-0.15, 0.15)) / 19
    x, y = math.cos(a) * 1.55, math.sin(a) * 1.55
    w, h, turn = random.uniform(0.22, 0.30), random.uniform(0.20, 0.34), random.uniform(0, 1)
    low = [(x + math.cos(turn + k * math.tau / 6) * w, y + math.sin(turn + k * math.tau / 6) * w, 0) for k in range(6)]
    top = [(x + (p - x) * 0.62 + random.uniform(-0.03, 0.03), y + (q - y) * 0.62, h * random.uniform(0.85, 1.1)) for p, q, _ in low]
    add(f"stone{i % 3}", low + top, [(k, (k + 1) % 6, 6 + (k + 1) % 6) for k in range(6)] + [(k, 6 + (k + 1) % 6, 6 + k) for k in range(6)]
        + [(6, 7 + k, 8 + k) for k in range(4)], [(0.62, 0.61, 0.58), (0.54, 0.54, 0.53), (0.68, 0.65, 0.60)][i % 3])

leaf, blades = pad(), reeds()
for x, y, s, turn in [(-0.55, 0.45, 0.30, 0.4), (-0.95, 0.10, 0.22, 2.2), (-0.35, 0.95, 0.24, 4.0), (0.75, -0.55, 0.27, 1.2), (0.95, -0.10, 0.18, 5.2)]:
    c, d = math.cos(turn) * s, math.sin(turn) * s
    z = 0.18 + s * 0.02
    add("pad", [(x - c + d, y - d - c, z), (x + c + d, y + d - c, z), (x + c - d, y + d + c, z), (x - c - d, y - d + c, z)],
        [(0, 1, 2, 3)], (1, 1, 1), [(0, 0), (1, 0), (1, 1), (0, 1)], leaf)
for x, y, s in [(-0.75, 1.0, 1.0), (-1.05, 0.75, 0.85), (0.95, 0.95, 0.9)]:
    for turn in (0.3, 0.3 + math.pi / 3, 0.3 + 2 * math.pi / 3):
        c, d = math.cos(turn) * 0.42 * s, math.sin(turn) * 0.42 * s
        board = [(x - c, y - d, 0.05), (x + c, y + d, 0.05), (x + c, y + d, 0.05 + s), (x - c, y - d, 0.05 + s)]
        # Only the front of a face is drawn, so every blade gets a second one for its back.
        uv = [(0.02, 0.01), (0.98, 0.01), (0.98, 0.99), (0.02, 0.99)]
        add("reeds", board, [(0, 1, 2, 3)], (1, 1, 1), uv, blades)
        add("reeds", board, [(3, 2, 1, 0)], (1, 1, 1), uv, blades)

# One object, so that each material is one part.
bpy.ops.object.select_all(action="SELECT")
bpy.context.view_layer.objects.active = bpy.context.scene.objects[0]
bpy.ops.object.join()
bpy.ops.export_scene.gltf(filepath=os.path.join(HERE, "pond.glb"), export_format="GLB", export_yup=True, export_animations=False)
