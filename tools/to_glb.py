# SPDX-License-Identifier: MPL-2.0
"""Turns work from other programs into the .glb files the engine reads. Needs Blender 4.2 or newer:

    blender --background --factory-startup --python tools/to_glb.py -- level.fbx level.glb

Reads .blend, .fbx, .obj, .gltf, .glb, .usd/.usdc/.usdz, .stl and .ply. It makes every picture a PNG of at most
2048 pixels, applies modifiers, and splits other shapes into triangles. Meshes stay shared between their copies.
"""
import array
import os
import sys

import bpy

source, target = [os.path.abspath(p) for p in sys.argv[sys.argv.index("--") + 1:][:2]]
kind = os.path.splitext(source)[1].lower()
if kind == ".blend":
    bpy.ops.wm.open_mainfile(filepath=source, use_scripts=False)
else:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    readers = {
        ".fbx": lambda: bpy.ops.import_scene.fbx(filepath=source),
        ".obj": lambda: bpy.ops.wm.obj_import(filepath=source),
        ".gltf": lambda: bpy.ops.import_scene.gltf(filepath=source),
        ".glb": lambda: bpy.ops.import_scene.gltf(filepath=source),
        ".stl": lambda: bpy.ops.wm.stl_import(filepath=source),
        ".ply": lambda: bpy.ops.wm.ply_import(filepath=source),
    }
    readers.update(dict.fromkeys([".usd", ".usdc", ".usda", ".usdz"], lambda: bpy.ops.wm.usd_import(filepath=source)))
    if kind not in readers:
        sys.exit(f"cannot read {kind} files")
    readers[kind]()

for image in list(bpy.data.images):
    if image.source not in {"FILE", "GENERATED"} or not image.has_data and not image.size[0]:
        print(f"note: the picture {image.name} was not found")
        continue
    wide, high = image.size
    if max(wide, high) > 2048:
        k = 2048 / max(wide, high)
        image.scale(max(1, round(wide * k)), max(1, round(high * k)))
        print(f"note: made {image.name} smaller, from {wide} x {high}")
    if image.file_format != "PNG" or max(wide, high) > 2048 or not image.packed_file:
        # A fresh picture forgets the old file, whose ending would decide the kind that is written.
        fresh = bpy.data.images.new(image.name, *image.size, alpha=image.depth in {32, 64, 128})
        fresh.colorspace_settings.name = image.colorspace_settings.name
        dots = array.array("f", [0.0]) * len(image.pixels)
        image.pixels.foreach_get(dots)
        fresh.pixels.foreach_set(dots)
        fresh.pack()
        image.user_remap(fresh)
for material in bpy.data.materials:
    for node in material.node_tree.nodes if material.node_tree else []:
        if node.type == "TEX_IMAGE" and node.extension != "REPEAT":
            node.extension = "REPEAT"
            print(f"note: a picture of {material.name} now repeats")

# Applying modifiers gives every object a mesh of its own, so only do it when there are some.
apply = any(o.type != "MESH" and o.type in {"CURVE", "SURFACE", "FONT", "META"} or o.modifiers and not o.find_armature() for o in bpy.data.objects)
bpy.ops.export_scene.gltf(filepath=target, export_format="GLB", export_image_format="AUTO", export_apply=apply, export_yup=True,
                          export_cameras=True, export_lights=True, export_extras=False)
print(f"wrote {target}")
