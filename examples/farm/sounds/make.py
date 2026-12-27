# SPDX-License-Identifier: MPL-2.0
"""Makes every sound from numbers alone; nothing is recorded or copied. Needs numpy; the Python inside Blender has it."""
import os
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
random = np.random.default_rng(4)


def band(count, rate, low, high):
    """Noise between two frequencies that repeats without a seam."""
    f = np.fft.rfftfreq(count, 1 / rate)
    shape = 1 / (1 + (low / np.maximum(f, 1)) ** 4) / (1 + (f / high) ** 4)
    out = np.fft.irfft(np.fft.rfft(random.normal(size=count)) * shape, count)
    return out / np.abs(out).max()


def save(name, rate, samples, peak, fade=0.004):
    if fade:
        n = int(rate * fade)
        samples = samples.copy()
        samples[:n] *= np.linspace(0, 1, n)
        samples[-n:] *= np.linspace(1, 0, n)
    data = np.round(samples / np.abs(samples).max() * peak * 32767).astype("<i2")
    with wave.open(os.path.join(HERE, name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(data.tobytes())


def step(name, seed):
    """Heel, then sole, brushing through grass."""
    rate, count = 16000, 3200
    t = np.arange(count) / rate
    hit = lambda at, up, down: np.where(t > at, (1 - np.exp(-(t - at) / up)) * np.exp(-(t - at) / down), 0)
    thud = np.sin(2 * np.pi * (70 + 8 * seed) * t) * hit(0.0, 0.004, 0.022)
    brush = band(count, rate, 900, 3200) * (hit(0.0, 0.006, 0.022) + 0.8 * hit(0.055 + 0.008 * seed, 0.012, 0.03))
    save(name, rate, 0.55 * thud + 0.75 * brush, 0.8)


def chirps(name, notes):
    """Each note is (start, length, from Hz, to Hz)."""
    rate = 22050
    out = np.zeros(int(rate * (max(a + b for a, b, _, _ in notes) + 0.03)))
    for start, length, low, high in notes:
        n = int(rate * length)
        x = np.linspace(0, 1, n)
        pitch = low + (high - low) * x + 90 * np.sin(2 * np.pi * 28 * x * length)
        tone = np.sin(2 * np.pi * np.cumsum(pitch) / rate)
        out[int(rate * start):][:n] += tone * np.sin(np.pi * x) ** 1.5
    save(name, rate, out, 0.7)


for i in range(3):
    step(f"step{i + 1}.wav", i)

rate = 8000
count = rate * 8
t = np.arange(count) / count
gust = 0.62 + 0.25 * np.sin(2 * np.pi * t) + 0.13 * np.sin(2 * np.pi * 3 * t + 1)
save("wind.wav", rate, band(count, rate, 90, 420) * gust + 0.10 * band(count, rate, 1200, 2600) * gust ** 2, 0.8, fade=0)

chirps("bird1.wav", [(0.00, 0.09, 3300, 4300), (0.13, 0.09, 3300, 4300), (0.26, 0.16, 4200, 2900)])
chirps("bird2.wav", [(0.00, 0.20, 2500, 2900), (0.26, 0.07, 3500, 3100), (0.36, 0.07, 3500, 3100), (0.46, 0.07, 3500, 3000)])

rate, n = 22050, 3300
x = np.arange(n) / rate
save("pop.wav", rate, np.sin(2 * np.pi * np.cumsum(420 + 520 * np.minimum(x / 0.05, 1)) / rate) * np.exp(-x / 0.035), 0.7)

# A crate: dragged over grass, a short piece at a time, and knocked. It rings as in examples/topple.
rate, n = 16000, 7200
grain = np.interp(np.arange(n), np.arange(0, n + 160, 160), random.uniform(0.45, 1, n // 160 + 1))
save("drag.wav", rate, (band(n, rate, 140, 700) + 0.5 * band(n, rate, 900, 2600)) * grain * np.sin(np.pi * np.arange(n) / n), 0.7)
rate, n = 22050, 4400
x = np.arange(n) / rate
ring = sum(a * np.sin(2 * np.pi * f * x) * np.exp(-x / d) for f, a, d in [(170, 1.0, 0.05), (381, 0.6, 0.03), (706, 0.35, 0.017), (1300, 0.2, 0.008)])
save("knock.wav", rate, ring + 0.5 * random.normal(size=n) * np.exp(-x / 0.004), 0.8)

# A cricket: three short trills of quick pulses.
rate, n = 22050, 13000
x = np.arange(n) / rate
trill = sum((x > a) * (x < a + 0.13) * np.sin(np.pi * np.clip((x - a) / 0.13, 0, 1)) for a in (0.02, 0.21, 0.40))
save("cricket.wav", rate, np.sin(2 * np.pi * 4400 * x) * trill * np.maximum(np.sin(2 * np.pi * 46 * x), 0) ** 2, 0.6)
