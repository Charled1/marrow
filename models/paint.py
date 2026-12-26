# SPDX-License-Identifier: MPL-2.0
"""One flat colour per material, given as the sRGB you see on screen."""
import bpy


def linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def paint(obj, name, rgb, add=False):
    material = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    material.use_nodes = True
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*[linear(c) for c in rgb], 1)
    if not add:
        obj.data.materials.clear()
    obj.data.materials.append(material)
