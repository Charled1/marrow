# SPDX-License-Identifier: MPL-2.0
# Writes finish.glb: three boards side by side, one with round studs from a normal map, one of metal from a picture, and one of glass.
#   python3 tools/stage/test/make.py
import json, math, pathlib, struct, zlib

SIDE = 32


def png(pixel):
    rows = b''.join(b'\0' + bytes(c for x in range(SIDE) for c in pixel(x, y)) for y in range(SIDE))
    chunk = lambda kind, data: struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', SIDE, SIDE, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(rows, 9)) + chunk(b'IEND', b''))


def stud(x, y):
    u, v = (x % 16 - 7.5) / 6, (7.5 - y % 16) / 6
    if u * u + v * v > 1:
        return 128, 128, 255
    return tuple(int(127.5 + 127.5 * c) for c in (u * .8, v * .8, math.sqrt(1 - .64 * (u * u + v * v))))


def patches(x, y):  # roughness in green, metal in blue
    return 0, 40 if (x // 8 + y // 8) % 2 else 200, 255 if y < 16 else 0


data, views, accessors = b'', [], []


def view(part):
    global data
    data += b'\0' * (-len(data) % 4)
    views.append({'buffer': 0, 'byteOffset': len(data), 'byteLength': len(part)})
    data += part
    return len(views) - 1


corners = [(-.5, 0), (.5, 0), (.5, 1), (-.5, 0), (.5, 1), (-.5, 1)]
for kind, numbers in [('VEC3', [n for x, y in corners for n in (x, y, 0)]), ('VEC3', [0, 0, 1] * 6),
                      ('VEC2', [n for x, y in corners for n in (x + .5, 1 - y)])]:
    accessors.append({'bufferView': view(struct.pack('<%df' % len(numbers), *numbers)), 'componentType': 5126, 'type': kind, 'count': 6})
images = [{'bufferView': view(png(p)), 'mimeType': 'image/png'} for p in (stud, patches)]
data += b'\0' * (-len(data) % 4)
document = json.dumps({
    'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0, 1, 2]}],
    'extensionsUsed': ['KHR_materials_transmission'],
    'nodes': [{'mesh': i, 'translation': [1.1 * i - 1.1, 0, 0]} for i in range(3)],
    'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'material': i}]} for i in range(3)],
    'materials': [
        {'pbrMetallicRoughness': {'baseColorFactor': [.6, .1, .08, 1], 'metallicFactor': 0, 'roughnessFactor': .3}, 'normalTexture': {'index': 0}},
        {'pbrMetallicRoughness': {'baseColorFactor': [.8, .6, .3, 1], 'metallicRoughnessTexture': {'index': 1}}},
        {'pbrMetallicRoughness': {'baseColorFactor': [.9, 1, .9, 1], 'metallicFactor': 0, 'roughnessFactor': 0},
         'extensions': {'KHR_materials_transmission': {'transmissionFactor': 1}}},
    ],
    'textures': [{'source': 0}, {'source': 1}], 'images': images,
    'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(data)}],
}, separators=(',', ':')).encode()
document += b' ' * (-len(document) % 4)
file = struct.pack('<III', 0x46546C67, 2, 28 + len(document) + len(data)) + struct.pack('<II', len(document), 0x4E4F534A) + document
pathlib.Path(__file__).with_name('finish.glb').write_bytes(file + struct.pack('<II', len(data), 0x4E4942) + data)
