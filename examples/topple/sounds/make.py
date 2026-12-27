# SPDX-License-Identifier: MPL-2.0
"""Makes the knock of wood from numbers alone; throw.wav is examples/farm/sounds/pop.wav. Needs numpy."""
import os
import wave

import numpy as np

rate, count = 22050, 4400
t = np.arange(count) / rate
random = np.random.default_rng(2)
# A crate rings at a few pitches that do not fit together, each gone sooner the higher it is.
ring = sum(a * np.sin(2 * np.pi * f * t) * np.exp(-t / d) for f, a, d in [(196, 1.0, 0.045), (437, 0.6, 0.028), (811, 0.35, 0.016), (1490, 0.2, 0.008)])
out = ring + 0.5 * random.normal(size=count) * np.exp(-t / 0.004)
out[-200:] *= np.linspace(1, 0, 200)
with wave.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "knock.wav"), "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(rate)
    w.writeframes(np.round(out / np.abs(out).max() * 0.8 * 32767).astype("<i2").tobytes())
