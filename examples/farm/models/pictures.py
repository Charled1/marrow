# SPDX-License-Identifier: MPL-2.0
"""Painted pictures that repeat without a seam, made with numbers alone. Colours are the sRGB you see on screen."""
import bpy
import numpy as np

SIZE = 256
Y, X = np.mgrid[0:SIZE, 0:SIZE] / SIZE  # X to the right, Y up


def noise(cells_x, cells_y, seed):
    """Smooth noise from 0 to 1 that repeats."""
    grid = np.random.default_rng(seed).random((cells_y, cells_x))
    x, y = X * cells_x, Y * cells_y
    i, j = x.astype(int), y.astype(int)
    u, v = x - i, y - j
    u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
    at = lambda a, b: grid[b % cells_y, a % cells_x]
    return (at(i, j) * (1 - u) + at(i + 1, j) * u) * (1 - v) + (at(i, j + 1) * (1 - u) + at(i + 1, j + 1) * u) * v


def shade(rgb, light, steps=14):
    """Few steps of light look brushed and keep the file small."""
    light = np.round(light * steps) / steps
    return np.clip(np.asarray(rgb)[None, None, :] * light[..., None], 0, 1)


def pick(cells, seed):
    """One random number for each whole-number cell."""
    return np.random.default_rng(seed).random(4096)[cells.astype(int) % 4096]


def grass():
    light = 0.86 + 0.16 * noise(5, 5, 1) + 0.14 * noise(23, 11, 2) + 0.12 * (noise(64, 24, 3) > 0.62)
    return shade((0.40, 0.60, 0.31), light)


def planks(rgb, count, seed):
    """Boards lying side by side along Y."""
    board, across = np.floor(X * count), (X * count) % 1
    grain = noise(count * 12, 3, seed) * 0.6 + noise(count * 5, 6, seed + 1) * 0.4
    light = 0.78 + 0.16 * pick(board, seed) + 0.22 * grain
    return shade(rgb, np.where((across < 0.05) | (across > 0.95), 0.45, light))


def bricks(rgb, across, up, gap, seed, spread=0.25):
    """Rows of blocks, every other row moved by half."""
    row = np.floor(Y * up)
    x = X * across + 0.5 * (row % 2)
    column, u, v = np.floor(x) % across, x % 1, (Y * up) % 1
    joint = (u < gap * across / up) | (v < gap)
    light = 0.86 + spread * pick(row * across + column, seed) + 0.10 * noise(16, 16, seed) + 0.06 * (v > 0.85)
    return shade(rgb, np.where(joint, 0.60, light))


def tiles():
    """Round roof tiles; each row hides the top of the one below."""
    up, across = 8, 8
    row = np.floor(Y * up)
    x = X * across + 0.5 * (row % 2)
    column, u, v = np.floor(x) % across, x % 1 - 0.5, (Y * up) % 1
    edge = 0.34 - np.sqrt(np.clip(0.25 - u * u, 0, None)) * 0.68
    under = v < edge
    light = 0.80 + 0.22 * pick(row * across + column, 7) + 0.16 * v + 0.06 * noise(24, 24, 8)
    return shade((0.80, 0.36, 0.26), np.where(under, 0.50, np.where(v < edge + 0.08, 1.12, light)))


def plaster():
    return shade((0.93, 0.87, 0.74), 0.93 + 0.08 * noise(7, 7, 11) + 0.05 * noise(40, 40, 12), 24)


def bark():
    ridge = noise(14, 3, 21) * 0.7 + noise(30, 6, 22) * 0.3
    return shade((0.47, 0.33, 0.22), 0.62 + 0.62 * ridge)


def needles():
    # Drooping rows of needles, darker towards the top of each.
    wave = (Y * 6 + 0.35 * np.abs(((X * 12) % 1) - 0.5)) % 1
    return shade((0.90, 1.0, 0.86), 0.70 + 0.26 * (1 - wave) + 0.16 * noise(48, 12, 31))


def image(name, pixels):
    out = bpy.data.images.new(name, SIZE, SIZE, alpha=False)
    flat = np.ones((SIZE, SIZE, 4), np.float32)
    flat[..., :3] = pixels
    out.pixels.foreach_set(flat.ravel())
    out.file_format = "PNG"
    out.pack()
    return out
