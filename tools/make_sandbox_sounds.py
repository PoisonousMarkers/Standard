#!/usr/bin/env python3
"""Generates the procedural sounds of the sandbox's audio scene (key 8) into
sandbox/assets/sounds/. Standard library only; deterministic (fixed seeds).

    python3 tools/make_sandbox_sounds.py

All files are 22050 Hz, 16-bit mono WAV. The *_loop files loop seamlessly."""
import math
import os
import random
import struct
import wave

RATE = 22050
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "sandbox", "assets", "sounds")


def write(name, samples):
    peak = max(1e-9, max(abs(s) for s in samples))
    scale = 0.85 / peak  # normalise to -1.4 dBFS
    path = os.path.join(OUT, name)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s * scale)) * 32767)) for s in samples))
    print(f"wrote {path} ({len(samples) / RATE:.2f} s)")


def loop_crossfade(samples, fade_seconds):
    """Make a loop seamless: the extra tail is faded into the start."""
    n = int(fade_seconds * RATE)
    body, tail = samples[:-n], samples[-n:]
    for i in range(n):
        t = i / n
        body[i] = body[i] * math.sin(t * math.pi / 2) + tail[i] * math.cos(t * math.pi / 2)
    return body


def lowpass(samples, cutoff):
    a = 1.0 - math.exp(-2.0 * math.pi * cutoff / RATE)
    y, out = 0.0, []
    for s in samples:
        y += a * (s - y)
        out.append(y)
    return out


def fire(seconds=2.0):
    rng = random.Random(11)
    n = int((seconds + 0.25) * RATE)
    # Low roar: brown-ish noise.
    roar = lowpass([rng.uniform(-1, 1) for _ in range(n)], 300.0)
    out = [r * 2.5 for r in roar]
    # Crackles: short bright decaying clicks at random times.
    t = 0.0
    while t < seconds + 0.25:
        t += rng.expovariate(14.0)
        start = int(t * RATE)
        amp = rng.uniform(0.15, 0.9)
        length = int(rng.uniform(0.004, 0.02) * RATE)
        for i in range(length):
            if start + i < n:
                out[start + i] += amp * rng.uniform(-1, 1) * math.exp(-i / (length * 0.25))
    return loop_crossfade(out, 0.25)


def drips(seconds=2.0):
    rng = random.Random(23)
    n = int(seconds * RATE)
    out = [0.0] * n
    for t in (0.13, 0.71, 1.04, 1.58):
        start = int(t * RATE)
        f0 = rng.uniform(700, 1100)
        length = int(0.12 * RATE)
        phase = 0.0
        for i in range(length):
            k = i / RATE
            f = f0 * (1.0 + 2.5 * k / 0.12)  # the "plop" rises
            phase += 2 * math.pi * f / RATE
            out[(start + i) % n] += math.sin(phase) * math.exp(-k * 45.0)
    # A faint wet room tone under the drops.
    room = lowpass([rng.uniform(-1, 1) for _ in range(n + int(0.1 * RATE))], 900.0)
    room = loop_crossfade(room, 0.1)
    return [o + 0.04 * r for o, r in zip(out, room)]


def hum(seconds=1.0):
    n = int(seconds * RATE)
    out = []
    for i in range(n):
        t = i / RATE
        s = (math.sin(2 * math.pi * 60 * t) + 0.5 * math.sin(2 * math.pi * 120 * t) +
             0.25 * math.sin(2 * math.pi * 180 * t) + 0.12 * math.sin(2 * math.pi * 300 * t))
        s *= 0.8 + 0.2 * math.sin(2 * math.pi * 4 * t)  # throb
        out.append(s)
    return out


def buzz(seconds=0.5):
    rng = random.Random(5)
    n = int(seconds * RATE)
    out = []
    for i in range(n):
        t = i / RATE
        saw = 2.0 * ((110 * t) % 1.0) - 1.0
        saw2 = 2.0 * ((220 * t + 0.3) % 1.0) - 1.0
        out.append(0.6 * saw + 0.3 * saw2 + 0.05 * rng.uniform(-1, 1))
    return lowpass(out, 2500.0)


def chimes(seconds=3.0):
    rng = random.Random(42)
    n = int(seconds * RATE)
    out = [0.0] * n
    notes = [523.25, 659.25, 783.99, 987.77, 1046.5]
    for t in (0.0, 0.55, 0.9, 1.6, 2.3, 2.6):
        f = rng.choice(notes)
        start = int(t * RATE)
        length = int(2.0 * RATE)
        for i in range(length):
            k = i / RATE
            s = (math.sin(2 * math.pi * f * k) + 0.4 * math.sin(2 * math.pi * f * 2.76 * k) * math.exp(-k * 4) +
                 0.2 * math.sin(2 * math.pi * f * 5.4 * k) * math.exp(-k * 8))
            out[(start + i) % n] += 0.5 * s * math.exp(-k * 2.2)
    return out


def clap(seed, cutoff):
    rng = random.Random(seed)
    n = int(0.2 * RATE)
    out = []
    for i in range(n):
        k = i / RATE
        env = math.exp(-k * 40.0) + 0.5 * math.exp(-max(0.0, k - 0.012) * 60.0) * (k > 0.012)
        out.append(rng.uniform(-1, 1) * env)
    return lowpass(out, cutoff)


def main():
    os.makedirs(OUT, exist_ok=True)
    write("fire_loop.wav", fire())
    write("drips_loop.wav", drips())
    write("hum_loop.wav", hum())
    write("buzz_loop.wav", buzz())
    write("chimes_loop.wav", chimes())
    for i, cutoff in enumerate((3500.0, 5000.0, 7000.0)):
        write(f"clap_{i + 1}.wav", clap(100 + i, cutoff))


if __name__ == "__main__":
    main()
