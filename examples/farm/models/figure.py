# SPDX-License-Identifier: MPL-2.0
"""A low-poly figure with bones and clips, made from numbers. The figure faces -Y, which becomes +Z in glTF. Its left is +X."""
import math
import os

import bpy
from mathutils import Euler, Vector

from paint import paint

HERE = os.path.dirname(os.path.abspath(__file__))
FPS = 30


class Figure:
    def __init__(self, bones):
        """`bones` maps a name to its parent, head and tail."""
        self.bones = bones
        self.vertices, self.faces, self.colors, self.owners = [], [], [], []

    def loft(self, bone, rings, sides, color, turn=0.0):
        """Stacks rings of (centre, x radius, y radius) into one closed part that follows `bone`."""
        base = len(self.vertices)
        for centre, rx, ry in rings:
            for i in range(sides):
                a = 2 * math.pi * i / sides + turn
                self.vertices.append(Vector(centre) + Vector((math.cos(a) * rx, math.sin(a) * ry, 0)))
                self.owners.append(bone)
        for r in range(len(rings) - 1):
            for i in range(sides):
                j = (i + 1) % sides
                a, b = base + r * sides, base + (r + 1) * sides
                self.faces.append((a + i, a + j, b + j, b + i))
                self.colors.append(color)
        top = base + (len(rings) - 1) * sides
        self.faces.append(tuple(base + i for i in reversed(range(sides))))
        self.faces.append(tuple(top + i for i in range(sides)))
        self.colors.extend((color, color))

    def build(self):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.scene.render.fps = FPS
        self.armature = armature = bpy.data.objects.new("figure", bpy.data.armatures.new("figure"))
        bpy.context.collection.objects.link(armature)
        bpy.context.view_layer.objects.active = armature
        bpy.ops.object.mode_set(mode="EDIT")
        for name, (parent, head, tail) in self.bones.items():
            bone = armature.data.edit_bones.new(name)
            bone.head, bone.tail = head, tail
            if parent:
                bone.parent = armature.data.edit_bones[parent]
        bpy.ops.object.mode_set(mode="OBJECT")
        mesh = bpy.data.meshes.new("body")
        mesh.from_pydata(self.vertices, [], self.faces)
        body = bpy.data.objects.new("body", mesh)
        bpy.context.collection.objects.link(body)
        slots = {}
        for color in self.colors:
            if color not in slots:
                slots[color] = len(slots)
                paint(body, f"color{len(slots)}", color, add=True)
        for polygon, color in zip(mesh.polygons, self.colors):
            polygon.material_index = slots[color]
        for name in self.bones:
            body.vertex_groups.new(name=name).add([i for i, o in enumerate(self.owners) if o == name], 1.0, "REPLACE")
        body.parent = armature
        body.modifiers.new("armature", "ARMATURE").object = armature

    def swing(self, bone, x=0.0, y=0.0, z=0.0):
        """Turns a bone around the figure's own axes, whatever way the bone itself points."""
        pose = self.armature.pose.bones[bone]
        pose.rotation_mode = "QUATERNION"
        rest = pose.bone.matrix_local.to_quaternion()
        pose.rotation_quaternion = rest.inverted() @ Euler((x, y, z)).to_quaternion() @ rest

    def lift(self, bone, z):
        pose = self.armature.pose.bones[bone]
        pose.location = pose.bone.matrix_local.to_quaternion().inverted() @ Vector((0, 0, z))

    def record(self, name, frames, step, pose):
        """`pose` gets how far the clip is, from zero to one full turn."""
        self.armature.animation_data_create()
        self.armature.animation_data.action = action = bpy.data.actions.new(name)
        action.use_fake_user = True
        for frame in range(0, frames + 1, step):
            for bone in self.armature.pose.bones:
                bone.location = (0, 0, 0)
                bone.rotation_mode = "QUATERNION"
                bone.rotation_quaternion = (1, 0, 0, 0)
            pose(2 * math.pi * frame / frames)
            for bone in self.armature.pose.bones:
                bone.keyframe_insert("rotation_quaternion", frame=frame)
                bone.keyframe_insert("location", frame=frame)

    def save(self, name):
        bpy.ops.export_scene.gltf(filepath=os.path.join(HERE, name), export_format="GLB", export_yup=True, export_texcoords=False,
                                  export_animations=True, export_animation_mode="ACTIONS", export_force_sampling=True,
                                  export_optimize_animation_size=True, export_skins=True, export_def_bones=False)
