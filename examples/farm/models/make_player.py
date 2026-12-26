# SPDX-License-Identifier: MPL-2.0
"""Builds player.glb: a skinned low-poly farmer with an "idle" and a "walk" clip.

    blender --background --factory-startup --python models/make_player.py
"""
import math
import os
import sys

import bpy
from mathutils import Euler, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from paint import paint  # noqa: E402

FPS = 30
SKIN, SHIRT, PANTS, BOOT, STRAW, HAIR = (
    (0.90, 0.70, 0.55), (0.82, 0.32, 0.27), (0.25, 0.36, 0.55), (0.33, 0.22, 0.15), (0.90, 0.76, 0.42), (0.30, 0.19, 0.12))

# Bone: parent, head, tail. The figure faces -Y, which becomes +Z in glTF. Its left is +X.
BONES = {
    "hips": (None, (0, 0, 0.78), (0, 0, 0.95)),
    "chest": ("hips", (0, 0, 0.95), (0, 0, 1.32)),
    "head": ("chest", (0, 0, 1.36), (0, 0, 1.70)),
}
for side, x in (("L", 1), ("R", -1)):
    BONES[f"arm.{side}"] = ("chest", (0.25 * x, 0, 1.28), (0.29 * x, 0, 1.03))
    BONES[f"hand.{side}"] = (f"arm.{side}", (0.29 * x, 0, 1.03), (0.31 * x, 0, 0.76))
    BONES[f"leg.{side}"] = ("hips", (0.11 * x, 0, 0.78), (0.11 * x, 0, 0.42))
    BONES[f"foot.{side}"] = (f"leg.{side}", (0.11 * x, 0, 0.42), (0.11 * x, 0, 0.06))

vertices, faces, colors, owners = [], [], [], []


def loft(bone, rings, sides, color, turn=0.0):
    """Stacks rings of (centre, x radius, y radius) into one closed part that follows `bone`."""
    base = len(vertices)
    for centre, rx, ry in rings:
        for i in range(sides):
            a = 2 * math.pi * i / sides + turn
            vertices.append(Vector(centre) + Vector((math.cos(a) * rx, math.sin(a) * ry, 0)))
            owners.append(bone)
    for r in range(len(rings) - 1):
        for i in range(sides):
            j = (i + 1) % sides
            a, b = base + r * sides, base + (r + 1) * sides
            faces.append((a + i, a + j, b + j, b + i))
            colors.append(color)
    top = base + (len(rings) - 1) * sides
    faces.append(tuple(base + i for i in reversed(range(sides))))
    faces.append(tuple(top + i for i in range(sides)))
    colors.extend((color, color))


T = math.pi / 8
loft("hips", [((0, 0, 0.74), 0.20, 0.14), ((0, 0, 0.97), 0.21, 0.15)], 8, PANTS, T)
loft("chest", [((0, 0, 0.95), 0.215, 0.155), ((0, 0, 1.18), 0.245, 0.165), ((0, 0, 1.33), 0.19, 0.13)], 8, SHIRT, T)
loft("head", [((0, 0, 1.30), 0.07, 0.07), ((0, 0, 1.40), 0.07, 0.07)], 6, SKIN)
loft("head", [((0, 0, 1.37), 0.10, 0.10), ((0, 0, 1.46), 0.155, 0.15), ((0, 0, 1.60), 0.16, 0.155), ((0, 0, 1.68), 0.11, 0.11)], 8, SKIN, T)
loft("head", [((0, 0.03, 1.44), 0.15, 0.145), ((0, 0.02, 1.62), 0.17, 0.165)], 8, HAIR, T)
loft("head", [((0, 0, 1.61), 0.34, 0.34), ((0, 0, 1.64), 0.33, 0.33)], 10, STRAW)
loft("head", [((0, 0, 1.63), 0.19, 0.19), ((0, 0, 1.77), 0.15, 0.15)], 8, STRAW, T)
loft("head", [((0, -0.165, 1.49), 0.025, 0.03), ((0, -0.16, 1.54), 0.018, 0.02)], 5, SKIN)
for x in (-0.06, 0.06):
    loft("head", [((x, -0.142, 1.545), 0.017, 0.016), ((x, -0.142, 1.585), 0.017, 0.016)], 6, HAIR)
for side, x in (("L", 1), ("R", -1)):
    loft(f"arm.{side}", [((0.29 * x, 0, 1.01), 0.055, 0.06), ((0.25 * x, 0, 1.30), 0.075, 0.08)], 7, SHIRT)
    loft(f"hand.{side}", [((0.31 * x, 0, 0.84), 0.042, 0.047), ((0.29 * x, 0, 1.05), 0.05, 0.055)], 7, SKIN)
    loft(f"hand.{side}", [((0.312 * x, 0, 0.73), 0.04, 0.05), ((0.31 * x, 0, 0.85), 0.048, 0.056)], 7, SKIN)
    loft(f"leg.{side}", [((0.11 * x, 0, 0.40), 0.075, 0.08), ((0.105 * x, 0, 0.80), 0.10, 0.115)], 7, PANTS)
    loft(f"foot.{side}", [((0.11 * x, 0, 0.10), 0.068, 0.072), ((0.11 * x, 0, 0.44), 0.076, 0.082)], 7, PANTS)
    loft(f"foot.{side}", [((0.11 * x, -0.045, 0.0), 0.085, 0.15), ((0.11 * x, -0.035, 0.07), 0.085, 0.14), ((0.11 * x, 0, 0.17), 0.078, 0.085)], 8, BOOT, T)

bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete()
bpy.context.scene.render.fps = FPS

armature = bpy.data.objects.new("player", bpy.data.armatures.new("player"))
bpy.context.collection.objects.link(armature)
bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="EDIT")
for name, (parent, head, tail) in BONES.items():
    bone = armature.data.edit_bones.new(name)
    bone.head, bone.tail = head, tail
    if parent:
        bone.parent = armature.data.edit_bones[parent]
bpy.ops.object.mode_set(mode="OBJECT")

mesh = bpy.data.meshes.new("body")
mesh.from_pydata(vertices, [], faces)
body = bpy.data.objects.new("body", mesh)
bpy.context.collection.objects.link(body)
names = {SKIN: "skin", SHIRT: "shirt", PANTS: "pants", BOOT: "boot", STRAW: "straw", HAIR: "hair"}
slots = {}
for color, name in names.items():
    slots[color] = len(slots)
    paint(body, name, color, add=True)
for polygon, color in zip(mesh.polygons, colors):
    polygon.material_index = slots[color]
for name in BONES:
    body.vertex_groups.new(name=name).add([i for i, o in enumerate(owners) if o == name], 1.0, "REPLACE")
body.parent = armature
body.modifiers.new("armature", "ARMATURE").object = armature


def swing(bone, x=0.0, y=0.0, z=0.0):
    """Turns a bone around the figure's own axes, whatever way the bone itself points."""
    pose = armature.pose.bones[bone]
    pose.rotation_mode = "QUATERNION"
    rest = pose.bone.matrix_local.to_quaternion()
    pose.rotation_quaternion = rest.inverted() @ Euler((x, y, z)).to_quaternion() @ rest


def record(name, frames, step, pose):
    armature.animation_data_create()
    armature.animation_data.action = action = bpy.data.actions.new(name)
    action.use_fake_user = True
    for frame in range(0, frames + 1, step):
        for bone in armature.pose.bones:
            bone.location = (0, 0, 0)
        pose(2 * math.pi * frame / frames)
        for bone in armature.pose.bones:
            bone.keyframe_insert("rotation_quaternion", frame=frame)
            bone.keyframe_insert("location", frame=frame)


def lift(z):
    hips = armature.pose.bones["hips"]
    hips.location = hips.bone.matrix_local.to_quaternion().inverted() @ Vector((0, 0, z))


def idle(t):
    lift(0)
    swing("hips")
    swing("chest", x=0.015 + 0.02 * math.sin(t))
    swing("head", x=-0.02 * math.sin(t), z=0.10 * math.sin(t))
    for side, x in (("L", 1), ("R", -1)):
        swing(f"arm.{side}", x=0.03 * math.sin(t), y=-0.06 * x)
        swing(f"hand.{side}", x=-0.12)
        swing(f"leg.{side}")
        swing(f"foot.{side}")


def walk(t):
    lift(0.022 * math.cos(2 * t) - 0.018)
    swing("hips", z=0.08 * math.sin(t))
    swing("chest", x=0.06, z=-0.16 * math.sin(t))
    swing("head", x=-0.04, z=0.08 * math.sin(t))
    # Around +X, a positive turn moves a hanging limb backwards, away from the face at -Y.
    for side, x, p in (("L", 1, t), ("R", -1, t + math.pi)):
        swing(f"leg.{side}", x=-0.52 * math.sin(p))
        swing(f"foot.{side}", x=0.12 + 0.75 * max(0.0, math.cos(p)) ** 1.5)
        swing(f"arm.{side}", x=0.55 * math.sin(p), y=-0.07 * x)
        swing(f"hand.{side}", x=-0.35 - 0.2 * math.sin(p + math.pi))


record("idle", 90, 5, idle)
record("walk", 24, 1, walk)
bpy.ops.export_scene.gltf(filepath=os.path.join(HERE, "player.glb"), export_format="GLB", export_yup=True, export_texcoords=False,
                          export_animations=True, export_animation_mode="ACTIONS", export_force_sampling=True,
                          export_optimize_animation_size=True, export_skins=True, export_def_bones=False)
