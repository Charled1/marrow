# SPDX-License-Identifier: MPL-2.0
"""Builds hen.glb with the clips "idle", "peck", "walk" and "run".

    blender --background --factory-startup --python models/make_hen.py
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from figure import Figure  # noqa: E402

FEATHER, TAIL, COMB, BEAK, EYE = (0.95, 0.91, 0.83), (0.62, 0.42, 0.28), (0.82, 0.18, 0.16), (0.93, 0.62, 0.16), (0.10, 0.08, 0.08)

BONES = {
    "body": (None, (0, 0.02, 0.20), (0, 0.02, 0.32)),
    "neck": ("body", (0, -0.10, 0.27), (0, -0.14, 0.38)),
    "head": ("neck", (0, -0.14, 0.38), (0, -0.14, 0.46)),
}
for side, x in (("L", 1), ("R", -1)):
    BONES[f"wing.{side}"] = ("body", (0.095 * x, -0.03, 0.31), (0.115 * x, 0.08, 0.24))
    BONES[f"leg.{side}"] = ("body", (0.05 * x, 0.02, 0.17), (0.05 * x, 0.02, 0.01))

f = Figure(BONES)
T = math.pi / 8
f.loft("body", [((0, 0.02, 0.13), 0.06, 0.08), ((0, 0.01, 0.19), 0.115, 0.155), ((0, 0.01, 0.27), 0.12, 0.165), ((0, -0.01, 0.34), 0.07, 0.11)], 8, FEATHER, T)
f.loft("body", [((0, 0.12, 0.25), 0.055, 0.05), ((0, 0.19, 0.36), 0.045, 0.05), ((0, 0.21, 0.43), 0.018, 0.03)], 6, TAIL)
f.loft("neck", [((0, -0.09, 0.25), 0.08, 0.075), ((0, -0.125, 0.34), 0.05, 0.05), ((0, -0.14, 0.40), 0.042, 0.042)], 7, FEATHER)
f.loft("head", [((0, -0.145, 0.375), 0.045, 0.05), ((0, -0.15, 0.42), 0.052, 0.058), ((0, -0.145, 0.465), 0.03, 0.035)], 7, FEATHER)
f.loft("head", [((0, -0.145, 0.455), 0.010, 0.045), ((0, -0.14, 0.50), 0.007, 0.028)], 6, COMB)
f.loft("head", [((0, -0.195, 0.345), 0.012, 0.012), ((0, -0.195, 0.385), 0.014, 0.012)], 5, COMB)
f.loft("head", [((0, -0.215, 0.395), 0.010, 0.030), ((0, -0.205, 0.422), 0.014, 0.022)], 5, BEAK)
for x in (-0.046, 0.046):
    f.loft("head", [((x, -0.165, 0.422), 0.010, 0.012), ((x, -0.165, 0.444), 0.010, 0.012)], 5, EYE)
for side, x in (("L", 1), ("R", -1)):
    f.loft(f"wing.{side}", [((0.118 * x, 0.05, 0.195), 0.012, 0.05), ((0.125 * x, 0.02, 0.25), 0.018, 0.10), ((0.105 * x, 0.0, 0.315), 0.012, 0.06)], 7, TAIL)
    f.loft(f"leg.{side}", [((0.05 * x, 0.02, 0.01), 0.010, 0.010), ((0.05 * x, 0.02, 0.17), 0.016, 0.016)], 5, BEAK)
    f.loft(f"leg.{side}", [((0.05 * x, -0.01, 0.0), 0.032, 0.048), ((0.05 * x, 0.0, 0.016), 0.022, 0.034)], 6, BEAK)
f.build()


def idle(t):
    # A hen looks here, then there, with a jerk.
    look = math.tanh(6 * math.sin(t)) * 0.45
    f.swing("head", z=look, x=0.05 * math.sin(3 * t))
    f.swing("neck", x=0.04 * math.sin(2 * t))


def peck(t):
    down = max(0.0, math.sin(t * 0.5)) ** 0.6
    f.swing("body", x=0.42 * down)
    f.swing("neck", x=1.05 * down)
    f.swing("head", x=0.30 * down + 0.28 * down * max(0.0, math.sin(4 * t)))
    for side in "LR":
        f.swing(f"leg.{side}", x=-0.42 * down)


def walk(t):
    f.lift("body", 0.008 * math.cos(2 * t))
    f.swing("body", y=0.05 * math.sin(t))
    f.swing("neck", x=0.20 * math.sin(2 * t))
    f.swing("head", x=-0.20 * math.sin(2 * t))
    for side, p in (("L", t), ("R", t + math.pi)):
        f.swing(f"leg.{side}", x=-0.55 * math.sin(p))


def run(t):
    f.lift("body", 0.02 + 0.02 * math.cos(2 * t))
    f.swing("body", x=0.22, y=0.09 * math.sin(t))
    f.swing("neck", x=0.35 + 0.12 * math.sin(2 * t))
    f.swing("head", x=-0.45)
    for side, x, p in (("L", 1, t), ("R", -1, t + math.pi)):
        f.swing(f"leg.{side}", x=-0.25 - 0.9 * math.sin(p))
        f.swing(f"wing.{side}", y=-x * (0.75 + 0.45 * math.sin(4 * t)))


f.record("idle", 75, 1, idle)
f.record("peck", 36, 1, peck)
f.record("walk", 15, 1, walk)
f.record("run", 12, 1, run)
f.save("hen.glb")
