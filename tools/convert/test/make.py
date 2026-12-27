# SPDX-License-Identifier: MPL-2.0
"""Makes village.glb, a level that asks the converter for everything it should handle:
    blender --background --factory-startup --python tools/convert/test/make.py -- tools/convert/test/village.glb
"""
import math
import os
import random
import sys

import bpy

bpy.ops.wm.read_factory_settings(use_empty=True)
random.seed(4)


def paint(name, color, picture=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    skin = m.node_tree.nodes["Principled BSDF"]
    skin.inputs["Base Color"].default_value = (*color, 1)
    if picture:
        t = m.node_tree.nodes.new("ShaderNodeTexImage")
        t.image = picture
        m.node_tree.links.new(t.outputs["Color"], skin.inputs["Base Color"])
    return m


tiles = bpy.data.images.new("tiles", 32, 32)
tiles.pixels = [c for y in range(32) for x in range(32)
                for c in ((0.35, 0.3, 0.28, 1) if y % 8 == 0 or (x + y // 8 * 8) % 16 == 0 else (0.72, 0.42 + 0.03 * (x % 3), 0.3, 1))]
tiles.pack()
brick, leaf, wood, grass, stone = paint("brick", (1, 1, 1), tiles), paint("leaf", (0.1, 0.35, 0.08)), paint("wood", (0.3, 0.15, 0.06)), paint("grass", (0.2, 0.42, 0.12)), paint("stone", (0.4, 0.42, 0.45))


def make(name, build, *paints):
    build()
    o = bpy.context.object
    for m in paints:
        o.data.materials.append(m)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    o.name = o.data.name = name
    return o


def copy(o, name, at, turn=(0, 0, 0), size=(1, 1, 1), parent=None):
    c = o.copy()
    c.name, c.location, c.rotation_euler, c.scale, c.parent = name, at, turn, size, parent
    bpy.context.collection.objects.link(c)
    return c


ops = bpy.ops.mesh
ground = make("Ground", lambda: ops.primitive_plane_add(size=24), grass)
house = make("House", lambda: ops.primitive_cube_add(size=1, location=(0, 0, 1), scale=(3, 2.4, 2)), brick)
trunk = make("Trunk", lambda: ops.primitive_cylinder_add(vertices=8, radius=0.15, depth=1, location=(0, 0, 0.5)), wood)
crown = make("Crown", lambda: ops.primitive_ico_sphere_add(subdivisions=1, radius=0.8, location=(0, 0, 1.5)), leaf)
bpy.ops.object.select_all(action="DESELECT")
trunk.select_set(True)
crown.select_set(True)
bpy.context.view_layer.objects.active = trunk
bpy.ops.object.join()
trunk.name = trunk.data.name = "Tree"
trunk.location = (-4, 3, 0)
for i in range(7):  # one model, many headings and sizes
    a, s = 0.8 * i + 0.3, random.uniform(0.8, 1.5)
    copy(trunk, f"Tree.{i + 1:03}", (6 * math.cos(a), 6 * math.sin(a), 0), (0, 0, random.uniform(0, 6)), (s, s, s))
log = make("Log", lambda: ops.primitive_cylinder_add(vertices=10, radius=0.2, depth=2), wood)
log.location, log.rotation_euler = (2.6, -2.2, 0.2), (math.pi / 2, 0, 0.4)  # lying: tilted, but alike
copy(log, "Log 2", (3.1, -2.2, 0.2), (math.pi / 2, 0, 1.2))
wall = make("Wall", lambda: ops.primitive_cube_add(size=1, location=(0, 0, 0.5)), stone)
wall.location, wall.scale = (-3, -3, 0), (3, 0.3, 0.8)  # stretched
ramp = make("Ramp", lambda: ops.primitive_cone_add(vertices=3, radius1=0.7, depth=1.2, location=(0.4, 0, 0.6)), stone)
ramp.location = (0, -3.4, 0)
copy(ramp, "Ramp mirrored", (1.6, -3.4, 0), size=(-1, 1, 1))
yard = bpy.data.objects.new("Yard", None)  # a parent that turns and moves its children
yard.location, yard.rotation_euler = (-6, -1, 0), (0, 0, 0.6)
bpy.context.collection.objects.link(yard)
for i in range(3):
    copy(wall, f"Post {i}", (i * 1.2, 0, 0), size=(0.2, 0.2, 1.1), parent=yard)
start = bpy.data.objects.new("Start", None)  # an empty that marks a place
start.location, start.rotation_euler = (1, -5, 0), (0, 0, math.pi / 2)
bpy.context.collection.objects.link(start)
sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
eye = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
lamp = bpy.data.objects.new("Lantern", bpy.data.lights.new("Lantern", "POINT"))
lamp.location, lamp.data.color, lamp.data.energy = (2, -4, 2.5), (1, 0.7, 0.4), 100
for o in (sun, eye, lamp):
    bpy.context.collection.objects.link(o)
target = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
if target.endswith(".fbx"):
    bpy.ops.export_scene.fbx(filepath=target, path_mode="COPY", embed_textures=True)
elif target.endswith(".blend"):
    bpy.ops.wm.save_as_mainfile(filepath=target)
else:
    bpy.ops.export_scene.gltf(filepath=target, export_format="GLB", export_yup=True, export_cameras=True, export_lights=True)
