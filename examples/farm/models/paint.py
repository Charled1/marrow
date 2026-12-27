# SPDX-License-Identifier: MPL-2.0
"""One colour or picture per material. Colours are the sRGB you see on screen."""
import bpy


def linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def paint(obj, name, rgb, add=False, picture=None, glow=None):
    """`glow` is the colour of its own light; the game says how much of it is on."""
    material = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    material.use_nodes = True
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*[linear(c) for c in rgb], 1)
    if glow:
        shader.inputs["Emission Color"].default_value = (*[linear(c) for c in glow], 1)
        shader.inputs["Emission Strength"].default_value = 1
    if picture and not shader.inputs["Base Color"].is_linked:
        tree = material.node_tree
        texture = tree.nodes.new("ShaderNodeTexImage")
        texture.image = picture
        colour = texture.outputs["Color"]
        if tuple(rgb) != (1, 1, 1):
            mix = tree.nodes.new("ShaderNodeMix")
            mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"
            mix.inputs["Factor"].default_value = 1
            tree.links.new(colour, mix.inputs["A"])
            mix.inputs["B"].default_value = (*[linear(c) for c in rgb], 1)
            colour = mix.outputs["Result"]
        tree.links.new(colour, shader.inputs["Base Color"])
    if not add:
        obj.data.materials.clear()
    obj.data.materials.append(material)
