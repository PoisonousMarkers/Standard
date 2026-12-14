# Generates the demo's sound effects and music loop (all original, synthesized).
import math, random, struct, sys, wave
RATE = 22050
out = sys.argv[1]

def write(name, samples):
    with wave.open(f"{out}/{name}", "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s)) * 32000)) for s in samples))

def env(t, attack, decay):
    return min(1.0, t / attack) * math.exp(-t / decay)

def spark():
    n = int(RATE * 0.45); s = []
    for i in range(n):
        t = i / RATE
        f2 = t > 0.07
        v = 0.5 * math.sin(2 * math.pi * 1318.5 * t) * env(t, 0.004, 0.12)
        if f2:
            u = t - 0.07
            v += 0.5 * math.sin(2 * math.pi * 1975.5 * u) * env(u, 0.004, 0.16)
            v += 0.12 * math.sin(2 * math.pi * 3951 * u) * env(u, 0.002, 0.05)
        s.append(v * 0.7)
    return s

def hit():
    random.seed(3); n = int(RATE * 0.4); s = []; lp = 0.0
    for i in range(n):
        t = i / RATE
        f = 140 * math.exp(-t * 6)
        thud = math.sin(2 * math.pi * f * t) * env(t, 0.003, 0.12)
        lp += 0.15 * (random.uniform(-1, 1) - lp)
        flutter = lp * (0.5 + 0.5 * math.sin(2 * math.pi * 38 * t)) * env(t, 0.01, 0.15)
        s.append(0.8 * thud + 1.2 * flutter)
    return s

def arpeggio(freqs, step, tail, decay, gain):
    n = int(RATE * (step * len(freqs) + tail)); s = [0.0] * n
    for k, f in enumerate(freqs):
        start = int(RATE * step * k)
        for i in range(start, n):
            t = (i - start) / RATE
            e = env(t, 0.006, decay)
            s[i] += gain * e * (math.sin(2 * math.pi * f * t) + 0.3 * math.sin(2 * math.pi * 2 * f * t))
    return s

def lose():
    n = int(RATE * 1.6); s = []; ph = 0.0
    for i in range(n):
        t = i / RATE
        f = 330 * math.exp(-t * 0.9)
        ph += 2 * math.pi * f / RATE
        vib = 1 + 0.08 * math.sin(2 * math.pi * 5 * t)
        s.append(0.45 * math.sin(ph * vib) * min(1, t / 0.02) * max(0.0, 1 - t / 1.6))
    return s

def cave_loop():
    # 8 s seamless loop: every partial completes a whole number of cycles.
    seconds = 8; n = RATE * seconds; s = []
    partials = [(55.0, 0.30, 0.125), (82.5, 0.20, 0.25), (110.0, 0.12, 0.375), (165.0, 0.06, 0.5), (220.0, 0.03, 0.625)]
    for i in range(n):
        t = i / RATE
        v = 0.0
        for f, a, lfo in partials:
            v += a * math.sin(2 * math.pi * f * t) * (0.6 + 0.4 * math.sin(2 * math.pi * lfo * t))
        # faint high shimmer, like distant water drops
        v += 0.025 * math.sin(2 * math.pi * 880 * t) * max(0.0, math.sin(2 * math.pi * 0.375 * t)) ** 8
        s.append(v * 0.8)
    return s

write("spark.wav", spark())
write("hit.wav", hit())
write("win.wav", arpeggio([523.25, 659.25, 783.99, 1046.5], 0.11, 0.9, 0.35, 0.28))
write("lose.wav", lose())
write("start.wav", arpeggio([392.0, 587.33], 0.08, 0.4, 0.2, 0.3))
write("cave_loop.wav", cave_loop())
