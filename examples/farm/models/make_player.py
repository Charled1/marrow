# SPDX-License-Identifier: MPL-2.0
"""Builds two people with the same bones: player.glb, the farmer, with the clips "idle", "walk", "run" and "push", and
villager.glb with "idle", "walk" and "wave".

    blender --background --factory-startup --python models/make_player.py
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from figure import Figure  # noqa: E402

T = math.pi / 8
SKIN, SHIRT, PANTS, BOOT, STRAW, HAIR = (
    (0.90, 0.70, 0.55), (0.82, 0.32, 0.27), (0.25, 0.36, 0.55), (0.33, 0.22, 0.15), (0.90, 0.76, 0.42), (0.30, 0.19, 0.12))
CREAM, TEAL, SCARF = (0.93, 0.88, 0.76), (0.18, 0.50, 0.50), (0.86, 0.55, 0.20)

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

def person(farmer):
    f = Figure(BONES)
    shirt, pants = (SHIRT, PANTS) if farmer else (CREAM, TEAL)
    f.loft("hips", [((0, 0, 0.74), 0.20, 0.14), ((0, 0, 0.97), 0.21, 0.15)], 8, pants, T)
    f.loft("chest", [((0, 0, 0.95), 0.215, 0.155), ((0, 0, 1.18), 0.245, 0.165), ((0, 0, 1.33), 0.19, 0.13)], 8, shirt, T)
    f.loft("head", [((0, 0, 1.30), 0.07, 0.07), ((0, 0, 1.40), 0.07, 0.07)], 6, SKIN)
    f.loft("head", [((0, 0, 1.37), 0.10, 0.10), ((0, 0, 1.46), 0.155, 0.15), ((0, 0, 1.60), 0.16, 0.155), ((0, 0, 1.68), 0.11, 0.11)], 8, SKIN, T)
    f.loft("head", [((0, 0.03, 1.44), 0.15, 0.145), ((0, 0.02, 1.62), 0.17, 0.165)], 8, HAIR, T)
    if farmer:
        f.loft("head", [((0, 0, 1.61), 0.34, 0.34), ((0, 0, 1.64), 0.33, 0.33)], 10, STRAW)
        f.loft("head", [((0, 0, 1.63), 0.19, 0.19), ((0, 0, 1.77), 0.15, 0.15)], 8, STRAW, T)
    else:
        f.loft("head", [((0, 0.02, 1.52), 0.185, 0.18), ((0, 0.02, 1.64), 0.18, 0.175), ((0, 0.02, 1.72), 0.10, 0.10)], 8, SCARF, T)
        f.loft("hips", [((0, 0, 0.50), 0.29, 0.25), ((0, 0, 0.99), 0.215, 0.158)], 10, TEAL)
    f.loft("head", [((0, -0.165, 1.49), 0.025, 0.03), ((0, -0.16, 1.54), 0.018, 0.02)], 5, SKIN)
    for x in (-0.06, 0.06):
        f.loft("head", [((x, -0.142, 1.545), 0.017, 0.016), ((x, -0.142, 1.585), 0.017, 0.016)], 6, HAIR)
    for side, x in (("L", 1), ("R", -1)):
        f.loft(f"arm.{side}", [((0.29 * x, 0, 1.01), 0.055, 0.06), ((0.25 * x, 0, 1.30), 0.075, 0.08)], 7, shirt)
        f.loft(f"hand.{side}", [((0.31 * x, 0, 0.84), 0.042, 0.047), ((0.29 * x, 0, 1.05), 0.05, 0.055)], 7, SKIN)
        f.loft(f"hand.{side}", [((0.312 * x, 0, 0.73), 0.04, 0.05), ((0.31 * x, 0, 0.85), 0.048, 0.056)], 7, SKIN)
        f.loft(f"leg.{side}", [((0.11 * x, 0, 0.40), 0.075, 0.08), ((0.105 * x, 0, 0.80), 0.10, 0.115)], 7, pants)
        f.loft(f"foot.{side}", [((0.11 * x, 0, 0.10), 0.068, 0.072), ((0.11 * x, 0, 0.44), 0.076, 0.082)], 7, pants)
        f.loft(f"foot.{side}", [((0.11 * x, -0.045, 0.0), 0.085, 0.15), ((0.11 * x, -0.035, 0.07), 0.085, 0.14), ((0.11 * x, 0, 0.17), 0.078, 0.085)], 8, BOOT, T)
    f.build()

    def idle(t):
        f.lift("hips", 0)
        f.swing("hips")
        f.swing("chest", x=0.015 + 0.02 * math.sin(t))
        f.swing("head", x=-0.02 * math.sin(t), z=0.10 * math.sin(t))
        for side, x in (("L", 1), ("R", -1)):
            f.swing(f"arm.{side}", x=0.03 * math.sin(t), y=-0.06 * x)
            f.swing(f"hand.{side}", x=-0.12)
            f.swing(f"leg.{side}")
            f.swing(f"foot.{side}")


    def walk(t):
        f.lift("hips", 0.022 * math.cos(2 * t) - 0.018)
        f.swing("hips", z=0.08 * math.sin(t))
        f.swing("chest", x=0.06, z=-0.16 * math.sin(t))
        f.swing("head", x=-0.04, z=0.08 * math.sin(t))
        # Around +X, a positive turn moves a hanging limb backwards, away from the face at -Y.
        for side, x, p in (("L", 1, t), ("R", -1, t + math.pi)):
            f.swing(f"leg.{side}", x=-0.52 * math.sin(p))
            f.swing(f"foot.{side}", x=0.12 + 0.75 * max(0.0, math.cos(p)) ** 1.5)
            f.swing(f"arm.{side}", x=0.55 * math.sin(p), y=-0.07 * x)
            f.swing(f"hand.{side}", x=-0.35 - 0.2 * math.sin(p + math.pi))

    def run(t):
        # Twice in a round both feet are off the ground.
        f.lift("hips", 0.045 * math.cos(2 * t + 0.6) - 0.03)
        f.swing("hips", z=0.12 * math.sin(t))
        f.swing("chest", x=0.24, z=-0.26 * math.sin(t))
        f.swing("head", x=-0.18, z=0.12 * math.sin(t))
        for side, x, p in (("L", 1, t), ("R", -1, t + math.pi)):
            f.swing(f"leg.{side}", x=-0.18 - 0.85 * math.sin(p))
            f.swing(f"foot.{side}", x=0.30 + 1.35 * max(0.0, math.cos(p - 0.25)) ** 1.3)
            f.swing(f"arm.{side}", x=0.80 * math.sin(p), y=-0.12 * x)
            f.swing(f"hand.{side}", x=-1.45 - 0.2 * math.sin(p + math.pi))

    def push(t):
        # Bent forward with both hands on something half as tall as the figure.
        f.lift("hips", 0.012 * math.cos(2 * t) - 0.05)
        f.swing("hips", x=0.10, z=0.05 * math.sin(t))
        f.swing("chest", x=0.42, z=-0.05 * math.sin(t))
        f.swing("head", x=-0.34)
        for side, x, p in (("L", 1, t), ("R", -1, t + math.pi)):
            f.swing(f"leg.{side}", x=0.02 - 0.46 * math.sin(p))
            f.swing(f"foot.{side}", x=0.20 + 0.62 * max(0.0, math.cos(p)) ** 1.5)
            f.swing(f"arm.{side}", x=-1.02 + 0.04 * math.sin(2 * t), y=0.06 * x)
            f.swing(f"hand.{side}", x=-0.42)

    def wave(t):
        idle(0)
        # Up, three times to and fro, and down again.
        up = min(1.0, t / 1.1, (2 * math.pi - t) / 1.1)
        up = up * up * (3 - 2 * up)
        shake = math.sin(t * 3.5) * up
        f.swing("chest", x=0.015, y=0.05 * up)
        f.swing("head", x=-0.06 * up, y=-0.10 * up)
        f.swing("arm.R", y=2.35 * up + 0.10 * shake)
        f.swing("hand.R", x=-0.12 * (1 - up), y=0.35 * up + 0.42 * shake)

    f.record("idle", 90, 5, idle)
    f.record("walk", 24, 1, walk)
    if farmer:
        f.record("run", 18, 1, run)
        f.record("push", 30, 1, push)
    else:
        f.record("wave", 60, 2, wave)
    f.save("player.glb" if farmer else "villager.glb")


person(True)
person(False)
