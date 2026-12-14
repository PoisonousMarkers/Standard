#!/usr/bin/env python3
"""Synthesise every sound for RELIEF (design.md section 10, "Audio plan").

Usage: python3 gen_sounds.py <output_folder>

Writes 22050 Hz mono 16-bit PCM WAVs. Music beds are 24 s seamless loops:
every periodic component completes a whole number of cycles over the loop,
and noise layers are filtered and then crossfaded tail-into-head.
Deterministic (fixed seeds), so re-running reproduces the same files.
"""

import os
import sys
import wave

import numpy as np

SR = 22050
LOOP_SECONDS = 24
LOOP_N = SR * LOOP_SECONDS
ONESHOT_PEAK = 10 ** (-3 / 20)   # -3 dBFS
MUSIC_PEAK = 10 ** (-9 / 20)     # -9 dBFS


def db(x):
    return 10 ** (x / 20.0)


# ---------------------------------------------------------------- basics

def t_axis(seconds):
    return np.arange(int(round(seconds * SR))) / SR


def loop_freq(f):
    """Nearest frequency that completes whole cycles over the loop."""
    cycles = max(1, int(round(f * LOOP_SECONDS)))
    return cycles / LOOP_SECONDS


def sine_sweep(f, n=None, phase=0.0):
    """Sine whose instantaneous frequency is the array (or scalar) f."""
    if np.isscalar(f):
        f = np.full(n, float(f))
    ph = 2 * np.pi * np.cumsum(f) / SR + phase
    return np.sin(ph)


def fade(x, fin=0.003, fout=0.005):
    x = x.copy()
    a = min(len(x), max(1, int(fin * SR)))
    b = min(len(x), max(1, int(fout * SR)))
    x[:a] *= np.linspace(0, 1, a)
    x[len(x) - b:] *= np.linspace(1, 0, b)
    return x


def exp_env(n, decay_s):
    """Exponential decay reaching -60 dB at decay_s."""
    t = np.arange(n) / SR
    return np.exp(-6.9078 * t / decay_s)


def hump(n, attack_frac=0.5, power=1.0):
    """Smooth swell up then down (0 at both ends)."""
    a = max(1, int(n * attack_frac))
    up = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, a))
    dn = 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, n - a))
    return np.concatenate([up, dn]) ** power


def place(dst, src, at_s, gain=1.0):
    i = int(round(at_s * SR))
    j = min(len(dst), i + len(src))
    dst[i:j] += gain * src[: j - i]
    return dst


# ------------------------------------------------------------- filtering

def _resp(freqs, lo=None, hi=None, order=2):
    """Butterworth-like magnitude response (zero phase)."""
    h = np.ones_like(freqs)
    f = np.maximum(freqs, 1e-6)
    if hi is not None:   # low-pass at hi
        h = h / np.sqrt(1 + (f / hi) ** (2 * order))
    if lo is not None:   # high-pass at lo
        h = h / np.sqrt(1 + (lo / f) ** (2 * order))
    return h


def fft_filter(x, lo=None, hi=None, order=2, circular=False, shape=None):
    """Zero-phase FFT filter. circular=True keeps a loop periodic;
    otherwise the signal is zero-padded so nothing wraps around."""
    n = len(x)
    pad = 0 if circular else min(SR, n) + 256
    X = np.fft.rfft(np.concatenate([x, np.zeros(pad)]))
    freqs = np.fft.rfftfreq(n + pad, 1 / SR)
    H = _resp(freqs, lo, hi, order)
    if shape is not None:
        H = H * shape(freqs)
    return np.fft.irfft(X * H, n + pad)[:n]


def formant_filter(x, formants):
    """Sum of Gaussian bands: formants = [(centre, bandwidth, gain), ...]."""
    def shape(fr):
        s = np.zeros_like(fr)
        for c, bw, g in formants:
            s += g * np.exp(-0.5 * ((fr - c) / (bw / 2.0)) ** 2)
        return s
    return fft_filter(x, shape=shape)


def svf_bandpass(x, fc, q=2.0):
    """Time-varying band-pass (TPT state-variable filter). fc may be an array."""
    n = len(x)
    fc = np.broadcast_to(np.asarray(fc, float), (n,))
    g = np.tan(np.pi * np.clip(fc, 20, SR * 0.45) / SR)
    k = 1.0 / q
    a1 = 1 / (1 + g * (g + k))
    a2 = g * a1
    a3 = g * a2
    ic1 = ic2 = 0.0
    out = np.empty(n)
    for i in range(n):
        v3 = x[i] - ic2
        v1 = a1[i] * ic1 + a2[i] * v3
        v2 = ic2 + a2[i] * ic1 + a3[i] * v3
        ic1 = 2 * v1 - ic1
        ic2 = 2 * v2 - ic2
        out[i] = v1
    return out


# ------------------------------------------------------------ generators

RNG = np.random.default_rng(1993)


def white(n):
    return RNG.standard_normal(n)


def loop_noise(lo=None, hi=None, order=2, brown=False, xfade_s=2.0):
    """Seamless LOOP_N-sample noise: filter a longer buffer, then crossfade
    the tail (past the loop end) into the head with an equal-power fade."""
    x = int(xfade_s * SR)
    raw = white(LOOP_N + x)
    if brown:
        # -6 dB/octave spectrum (brown), with a 20 Hz floor to kill rumble/DC
        shape = lambda fr: 1.0 / np.maximum(fr, 20.0)
        y = fft_filter(raw, lo=20, hi=hi, order=order, circular=True, shape=shape)
    else:
        y = fft_filter(raw, lo=lo, hi=hi, order=order, circular=True)
    out = y[:LOOP_N].copy()
    w = np.sin(np.linspace(0, np.pi / 2, x))           # 0 -> 1
    out[:x] = y[:x] * w + y[LOOP_N:LOOP_N + x] * np.cos(np.linspace(0, np.pi / 2, x))
    return out / (np.sqrt(np.mean(out ** 2)) + 1e-12)   # unit RMS


def loop_sine(f, amp=1.0, phase=0.0):
    t = np.arange(LOOP_N) / SR
    return amp * np.sin(2 * np.pi * loop_freq(f) * t + phase)


def loop_lfo(f, depth, phase=0.0):
    """1 - depth/2 + depth/2*cos(...): ranges [1-depth, 1]."""
    t = np.arange(LOOP_N) / SR
    return 1 - depth * (0.5 - 0.5 * np.cos(2 * np.pi * loop_freq(f) * t + phase))


def wind_layer():
    """Band-passed noise 300-800 Hz with a slow amplitude LFO (~0.07 Hz)."""
    n = loop_noise(lo=300, hi=800, order=3)
    # 0.07 Hz -> 2 cycles / 24 s (0.0833 Hz); second slower layer for variety
    lfo = loop_lfo(0.07, 0.75) * loop_lfo(1 / 24, 0.3, phase=1.3)
    return n * lfo


# ------------------------------------------------------------ music beds

def mus_dusk_layers():
    beat = loop_sine(55.0) + loop_sine(55.7, phase=0.7)        # slow 0.7 Hz beat
    brown = loop_noise(hi=200, brown=True) * db(-24)
    wind = wind_layer() * db(-30)
    # relative to the sine pair's RMS (~1.0)
    return beat * 0.5, brown, wind


def mus_dusk():
    b, n, w = mus_dusk_layers()
    return b + n + w


def mus_lit():
    base = mus_dusk()
    trem = loop_lfo(0.1, 0.6)                                  # 0.1 Hz -> 3/24 Hz
    upper = (loop_sine(82.4) + loop_sine(110.5, phase=1.1)) * 0.35 * trem
    return base + upper


def mus_seat():
    t = np.arange(LOOP_N) / SR
    period = 12.0                      # 24 s / 2 swells: 4 s swell + 8 s silence
    ph = np.mod(t, period)
    env = np.where(ph < 4.0, np.sin(np.pi * np.clip(ph, 0, 4.0) / 4.0) ** 2, 0.0)
    low = loop_sine(41.2) * env
    high = loop_sine(3520.0) * db(-40)
    return low + high


def mus_dawn():
    # "soft attack pad": each voice breathes in slowly over an 8 s / 12 s cycle
    pad_a = (loop_sine(220.0) + 0.5 * loop_sine(220.0 + 1 / 24, phase=0.4)) \
        * loop_lfo(1 / 8, 0.55)
    pad_b = (loop_sine(330.0, phase=0.9) + 0.5 * loop_sine(330.0 - 1 / 24, phase=2.0)) \
        * loop_lfo(1 / 12, 0.55, phase=np.pi / 2)
    pad = (pad_a + 0.7 * pad_b) * 0.35
    wind = wind_layer() * db(-24)
    low = loop_noise(hi=200, brown=True) * db(-30)
    return pad + wind + low


# ------------------------------------------------------------- one-shots

def knock_hit(freq, decay):
    n = int((decay + 0.03) * SR)
    body = sine_sweep(freq * (1 + 0.25 * exp_env(n, 0.02)), n) * exp_env(n, decay)
    noise = fft_filter(white(n), hi=900, order=2) * exp_env(n, decay * 0.4) * 0.35
    return fade(body + noise, 0.001, 0.01)


def knocks(count, freq=90, decay=0.12, gap=0.45):
    hit = knock_hit(freq, decay)
    out = np.zeros(int(((count - 1) * gap + decay + 0.1) * SR))
    for i in range(count):
        place(out, hit, i * gap, 1.0 - 0.06 * i)
    return out


def step_wood(seed):
    r = np.random.default_rng(100 + seed)
    n = int(0.06 * SR)
    cut = [420, 520, 360, 600][seed - 1] * r.uniform(0.9, 1.1)
    noise = fft_filter(r.standard_normal(n), hi=cut, order=2) * exp_env(n, 0.06)
    thump = sine_sweep(np.linspace(110, 70, n) * [1.0, 1.1, 0.92, 1.05][seed - 1], n) \
        * exp_env(n, 0.045)
    x = noise * 0.8 + thump * 0.6
    # tiny board creak transient on some steps
    if seed in (2, 4):
        c = fft_filter(r.standard_normal(n), lo=900, hi=1800) * exp_env(n, 0.02) * 0.1
        x += c
    return fade(x, 0.001, 0.008)


def click(dur=0.03, freq=1400, bright=1.0):
    n = int(dur * SR)
    tone = sine_sweep(freq, n) * exp_env(n, dur * 0.5)
    noise = fft_filter(white(n), lo=500, hi=3000 * bright) * exp_env(n, dur * 0.25) * 0.6
    return fade(tone * 0.6 + noise, 0.0005, 0.004)


def tap():
    return fade(fft_filter(click(0.03, 900), hi=2500), 0.0005, 0.004)


def clunk():
    n = int(0.08 * SR)
    body = sine_sweep(np.linspace(85, 65, n), n) * exp_env(n, 0.08)
    noise = fft_filter(white(n), hi=350, order=3) * exp_env(n, 0.05)
    x = body + noise * 0.8
    return fade(np.concatenate([x, np.zeros(int(0.02 * SR))]), 0.001, 0.01)


def hiss():
    n = int(0.4 * SR)
    x = fft_filter(white(n), lo=4000, hi=9000, order=3) * exp_env(n, 0.4)
    return fade(x, 0.005, 0.02)


def sting():
    n = int(0.06 * SR)
    t = np.arange(n) / SR
    sq = np.zeros(n)
    k = 1
    while 2000 * k < 7000:              # band-limited square (odd harmonics)
        sq += np.sin(2 * np.pi * 2000 * k * t) / k
        k += 2
    sq *= exp_env(n, 0.09)
    nz = fft_filter(white(n), lo=1000, hi=6000) * exp_env(n, 0.05) * 0.5
    tail_n = int(0.25 * SR)            # short dark noise tail so it lingers
    tail = fft_filter(white(tail_n), lo=200, hi=1500) * exp_env(tail_n, 0.25) * 0.15
    x = np.zeros(n + tail_n)
    x[:n] += sq * 0.6 + nz
    x[:tail_n] += tail
    return fade(fft_filter(x, hi=6500), 0.001, 0.02)


def take():
    out = np.zeros(int(0.16 * SR))
    place(out, fft_filter(click(0.025, 1100), hi=3000), 0.0)
    place(out, fft_filter(click(0.025, 800), hi=2500), 0.085, 0.8)
    return fade(out, 0.0005, 0.005)


def pour(pitch=1.0, seed=7):
    r = np.random.default_rng(seed)
    n = int(2.0 * SR)
    t = np.arange(n) / SR
    base = r.standard_normal(n)
    stream = fft_filter(base, lo=350 * pitch, hi=2200 * pitch, order=2)
    # 9 Hz bubbling LFO with jittered rate so it isn't mechanical
    rate = 9.0 * pitch * (1 + 0.15 * np.sin(2 * np.pi * 0.7 * t) + 0.1 * r.standard_normal(n).cumsum() / np.sqrt(n))
    lfo = 0.5 + 0.5 * np.sin(2 * np.pi * np.cumsum(rate) / SR)
    lfo = lfo ** 2
    x = stream * (0.35 + 0.65 * lfo)
    # little bubble chirps riding on the LFO peaks
    bub = np.zeros(n)
    m = int(0.04 * SR)
    for s in np.arange(0.05, 1.9, 1 / (9.0 * pitch)):
        if r.random() < 0.6:
            f0 = r.uniform(500, 900) * pitch
            b = sine_sweep(np.linspace(f0, f0 * 1.6, m), m) * exp_env(m, 0.035)
            place(bub, b, s + r.uniform(-0.01, 0.01), r.uniform(0.2, 0.5))
    x = x / (np.abs(x).max() + 1e-9) + bub * 0.6
    env = np.minimum(1, t / 0.12) * np.minimum(1, (2.0 - t) / 0.35)
    return fft_filter(x * env, hi=3500 * pitch)


def flame_catch():
    n = int(0.45 * SR)
    t = np.arange(n) / SR
    swell = np.where(t < 0.3, (t / 0.3) ** 2, np.exp(-(t - 0.3) / 0.05))
    roar = fft_filter(white(n), lo=150, hi=1800) * swell
    m = int(0.3 * SR)
    sweep = sine_sweep(np.geomspace(440, 880, m), m) * hump(m, 0.7) * 0.18
    x = roar.copy()
    x[:m] += sweep
    return fade(x, 0.005, 0.03)


def ratchet_click(r, freq):
    n = int(0.03 * SR)
    ping = sine_sweep(freq, n) * exp_env(n, 0.015)
    nz = fft_filter(r.standard_normal(n), lo=1500, hi=6000) * exp_env(n, 0.008)
    body = sine_sweep(320, n) * exp_env(n, 0.012) * 0.5
    return fade(ping * 0.4 + nz + body, 0.0005, 0.004)


def clock_wind():
    r = np.random.default_rng(31)
    out = np.zeros(int(1.3 * SR))
    for i in range(8):
        at = i * 0.15 + r.uniform(-0.012, 0.012)
        place(out, ratchet_click(r, 2600 + r.uniform(-150, 150)), max(0, at + 0.01),
              r.uniform(0.75, 1.0))
    return out


def clock_tick():
    n = int(0.004 * SR)
    r = np.random.default_rng(5)
    x = fft_filter(r.standard_normal(n), lo=1200, hi=5000) * exp_env(n, 0.004)
    x += sine_sweep(1800, n) * exp_env(n, 0.003) * 0.6
    tail = int(0.02 * SR)              # tiny wooden case resonance
    case = sine_sweep(650, tail) * exp_env(tail, 0.015) * 0.25
    out = np.zeros(tail)
    out[:n] += x
    out += case
    return fade(out, 0.0002, 0.003)


def bell(f0, dur, partials=((1.0, 1.0, 1.0), (2.76, 0.45, 0.55), (5.4, 0.22, 0.3))):
    """Partials: (ratio, gain, decay_fraction_of_dur)."""
    n = int(dur * SR)
    t = np.arange(n) / SR
    x = np.zeros(n)
    for ratio, g, dfrac in partials:
        f = f0 * ratio
        if f > SR * 0.45:
            continue
        env = exp_env(n, dur * dfrac)
        # pair of slightly detuned components for a slow shimmer
        x += g * env * (np.sin(2 * np.pi * f * t) + 0.35 * np.sin(2 * np.pi * f * 1.0015 * t + 1.0))
    strike = fft_filter(white(n), lo=1500, hi=5000) * exp_env(n, 0.01) * 0.15
    return fade(x + strike, 0.001, 0.05)


def clock_six():
    x = bell(880, 1.5, ((1.0, 1.0, 1.0), (2.0, 0.25, 0.5), (3.0, 0.08, 0.3)))
    return fade(x, 0.004, 0.05)


def bell_six():
    return bell(660, 3.0)


def bell_dull():
    x = bell(660, 0.8, ((1.0, 1.0, 0.7), (2.76, 0.45, 0.4), (5.4, 0.22, 0.2)))
    x = fft_filter(x, hi=300, order=1)        # gentle slope: muffled, not silent
    n = len(x)
    thud = sine_sweep(np.linspace(120, 80, n), n) * exp_env(n, 0.12) * 0.3
    return fade(x / np.abs(x).max() + thud, 0.002, 0.08)


def bell_seven():
    x = bell(330, 4.0)[::-1].copy()           # reversed, half pitch, 4 s
    return fade(x, 0.05, 0.012)


def blanket():
    n = int(0.3 * SR)
    x = fft_filter(white(n), lo=150, hi=1200) * hump(n, 0.35, 1.5)
    return fade(x, 0.005, 0.01)


def scratch():
    r = np.random.default_rng(66)
    out = np.zeros(int(1.2 * SR))
    tt = 0.02
    while tt < 1.12:
        d = r.uniform(0.015, 0.06)
        m = int(d * SR)
        c = r.uniform(1200, 3200)
        b = fft_filter(r.standard_normal(m), lo=c * 0.6, hi=c * 1.5) * hump(m, 0.2)
        # stroke = grainy amplitude roughness
        b *= 0.6 + 0.4 * np.abs(r.standard_normal(m))
        place(out, b, tt, r.uniform(0.4, 1.0))
        tt += d + r.choice([r.uniform(0.005, 0.03), r.uniform(0.06, 0.16)])
    return fade(fft_filter(out, hi=4500), 0.002, 0.02)


def whisper():
    r = np.random.default_rng(13)
    out = np.zeros(int(0.95 * SR))
    # "ff" : broad high fricative
    m = int(0.28 * SR)
    ff = formant_filter(r.standard_normal(m), [(3500, 3000, 1.0), (6500, 2500, 0.6)])
    place(out, ff * hump(m, 0.4, 1.2), 0.03, 0.8)
    # "lnt" : whispered vowel-ish formants gliding l -> n, then a soft "t"
    m = int(0.38 * SR)
    base = r.standard_normal(m)
    l_part = formant_filter(base, [(380, 150, 1.0), (1250, 250, 0.7), (2700, 400, 0.4)])
    n_part = formant_filter(base, [(300, 120, 1.0), (1700, 300, 0.5), (2500, 400, 0.3)])
    g = np.linspace(0, 1, m)
    lnt = (l_part * (1 - g) + n_part * g) * hump(m, 0.3, 1.0)
    lnt /= np.abs(lnt).max()
    place(out, lnt, 0.40, 1.0)
    tm = int(0.05 * SR)
    t_burst = formant_filter(r.standard_normal(tm), [(4200, 2000, 1.0)]) * exp_env(tm, 0.04)
    place(out, t_burst / np.abs(t_burst).max(), 0.81, 0.45)
    return fade(out, 0.005, 0.02)


def thud(dur=0.25, f0=80, f1=50, nz_cut=400, nz_gain=0.8, seed=0):
    r = np.random.default_rng(200 + seed)
    n = int(dur * SR)
    body = sine_sweep(np.linspace(f0, f1, n), n) * exp_env(n, dur)
    nz = fft_filter(r.standard_normal(n), hi=nz_cut, order=2) * exp_env(n, dur * 0.5)
    return fade(body + nz * nz_gain, 0.001, 0.01)


def creak(dur, f_lo, f_hi, seed, res=(650, 1500)):
    """Slow saw-sweep creak: irregular sawtooth (stick-slip) through two
    resonances."""
    r = np.random.default_rng(300 + seed)
    n = int(dur * SR)
    tt = np.arange(n) / SR
    curve = np.sin(np.pi * tt / dur) ** 0.7
    jitter = fft_filter(r.standard_normal(n), hi=6, order=1)
    jitter /= np.abs(jitter).max() + 1e-9
    f = f_lo + (f_hi - f_lo) * curve + 8 * jitter
    ph = np.cumsum(np.maximum(f, 5)) / SR
    saw = 2 * (ph - np.floor(ph)) - 1
    x = svf_bandpass(saw, res[0], q=6) + 0.6 * svf_bandpass(saw, res[1], q=8)
    amp = hump(n, 0.25, 0.8) * (0.7 + 0.3 * np.abs(jitter))
    return fade(x * amp, 0.01, 0.03)


def noise_sweep(dur, f_from, f_to, q=3.0, seed=0):
    r = np.random.default_rng(400 + seed)
    n = int(dur * SR)
    fc = np.geomspace(f_from, f_to, n)
    x = svf_bandpass(r.standard_normal(n), fc, q=q)
    return fade(x * hump(n, 0.6, 0.8), 0.005, 0.01)


def bolt():
    out = np.zeros(int(0.85 * SR))
    place(out, noise_sweep(0.5, 2500, 900, q=4, seed=1), 0.0, 0.6)
    place(out, thud(0.25, 140, 90, nz_cut=1200, seed=1), 0.48, 1.0)
    return out


def hatch_open():
    out = np.zeros(int(2.0 * SR))
    place(out, thud(0.12, 120, 90, nz_cut=800, nz_gain=0.5, seed=2), 0.0, 0.4)
    place(out, creak(1.7, 14, 42, seed=1, res=(520, 1150)), 0.08, 1.0)
    return out


def door_slam():
    out = np.zeros(int(1.3 * SR))
    place(out, thud(0.6, 75, 42, nz_cut=500, nz_gain=1.0, seed=3), 0.0, 1.0)
    r = np.random.default_rng(9)
    # rattle of the frame / latch just after
    for i in range(5):
        place(out, thud(0.05, 260 + 40 * i, 200, nz_cut=2500, nz_gain=0.6, seed=10 + i),
              0.07 + i * 0.045 + r.uniform(0, 0.01), 0.18 * (1 - i * 0.15))
    # dark room boom tail
    n = int(1.2 * SR)
    tail = fft_filter(white(n), hi=180, order=3) * exp_env(n, 1.0) * 0.25
    place(out, tail, 0.02)
    return fade(out, 0.0005, 0.05)


def bar_drop():
    out = np.zeros(int(0.9 * SR))
    place(out, noise_sweep(0.12, 1400, 600, q=3, seed=5), 0.0, 0.3)
    place(out, thud(0.3, 110, 70, nz_cut=900, seed=5), 0.1, 1.0)
    place(out, thud(0.15, 130, 90, nz_cut=900, seed=6), 0.27, 0.45)   # bounce
    place(out, thud(0.1, 140, 100, nz_cut=900, seed=7), 0.36, 0.18)
    return out


def bar_lift():
    out = np.zeros(int(0.75 * SR))
    place(out, thud(0.1, 130, 100, nz_cut=900, nz_gain=0.6, seed=8), 0.0, 0.5)
    place(out, noise_sweep(0.45, 500, 1600, q=3, seed=8), 0.06, 0.55)
    place(out, creak(0.35, 30, 55, seed=4, res=(800, 1700)), 0.12, 0.25)
    return out


def door_creak():
    return creak(1.8, 12, 48, seed=2, res=(600, 1400))


def door_rattle():
    r = np.random.default_rng(77)
    out = np.zeros(int(0.9 * SR))
    tt = 0.0
    i = 0
    while tt < 0.75:
        g = r.uniform(0.5, 1.0) * (1 - 0.6 * tt / 0.75)
        place(out, thud(0.08, r.uniform(110, 160), 90, nz_cut=1500, nz_gain=0.9, seed=20 + i),
              tt, g)
        tt += r.uniform(0.055, 0.11)
        i += 1
    return fade(out, 0.001, 0.03)


def breath():
    n = int(1.5 * SR)
    t = np.arange(n) / SR
    x = fft_filter(white(n), lo=120, hi=700, order=2)
    x += 0.3 * fft_filter(white(n), lo=1200, hi=2600) * hump(n, 0.55, 2.0)
    env = hump(n, 0.6, 1.6) * (1 + 0.08 * np.sin(2 * np.pi * 3.1 * t))
    return fade(x * env, 0.01, 0.02)


def gust():
    r = np.random.default_rng(21)
    n = int(2.0 * SR)
    t = np.arange(n) / SR
    fc = 380 + 450 * np.sin(np.pi * t / 2.0) ** 1.5 + 60 * np.sin(2 * np.pi * 1.3 * t)
    x = svf_bandpass(r.standard_normal(n), fc, q=1.6)
    x += 0.4 * fft_filter(r.standard_normal(n), hi=250) * hump(n, 0.5)
    return fade(x * hump(n, 0.45, 1.3), 0.01, 0.02)


def blip(freq):
    n = int(0.02 * SR)
    x = sine_sweep(freq, n)
    a = int(0.003 * SR)
    env = np.ones(n)
    env[:a] = np.linspace(0, 1, a)
    env[n - a * 2:] = np.linspace(1, 0, a * 2)
    return x * env


def bubble():
    n = int(0.08 * SR)
    f = 120 + 180 * np.exp(-np.arange(n) / SR / 0.025)      # 300 -> ~120 Hz
    x = sine_sweep(f, n) * hump(n, 0.12, 0.7)
    return fade(x, 0.002, 0.008)


def page():
    r = np.random.default_rng(88)
    n = int(0.25 * SR)
    out = np.zeros(n)
    base = fft_filter(r.standard_normal(n), lo=1200, hi=6000) * hump(n, 0.35, 1.0) * 0.35
    out += base
    tt = 0.01
    while tt < 0.22:                      # crinkles
        m = int(r.uniform(0.004, 0.015) * SR)
        c = fft_filter(r.standard_normal(m), lo=1800, hi=7000) * exp_env(m, m / SR)
        place(out, c, tt, r.uniform(0.3, 1.0) * np.sin(np.pi * tt / 0.25))
        tt += r.uniform(0.008, 0.035)
    return fade(out, 0.004, 0.02)


# -------------------------------------------------------------- registry

ONESHOTS = {
    "knock1": lambda: knocks(1),
    "knock3": lambda: knocks(3),
    "knock4": lambda: knocks(4),
    "knock_player": lambda: knocks(1, freq=140, decay=0.08),
    "step_wood_1": lambda: step_wood(1),
    "step_wood_2": lambda: step_wood(2),
    "step_wood_3": lambda: step_wood(3),
    "step_wood_4": lambda: step_wood(4),
    "tap": tap,
    "clunk": clunk,
    "hiss": hiss,
    "sting": sting,
    "take": take,
    "pour": lambda: pour(1.0, seed=7),
    "pour_dark": lambda: pour(0.6, seed=7),
    "flame_catch": flame_catch,
    "clock_wind": clock_wind,
    "clock_tick": clock_tick,
    "clock_six": clock_six,
    "bell_six": bell_six,
    "bell_dull": bell_dull,
    "bell_seven": bell_seven,
    "blanket": blanket,
    "scratch": scratch,
    "whisper": whisper,
    "bolt": bolt,
    "hatch_open": hatch_open,
    "door_slam": door_slam,
    "bar_drop": bar_drop,
    "bar_lift": bar_lift,
    "door_creak": door_creak,
    "door_rattle": door_rattle,
    "breath": breath,
    "gust": gust,
    "blip_wick": lambda: blip(440),
    "blip_tallow": lambda: blip(330),
    "blip_snuff": lambda: blip(110),
    "bubble": bubble,
    "page": page,
}

MUSIC = {
    "mus_dusk": mus_dusk,
    "mus_lit": mus_lit,
    "mus_seat": mus_seat,
    "mus_dawn": mus_dawn,
}


def normalise(x, peak, remove_dc=True):
    x = np.asarray(x, float)
    if remove_dc:
        x = x - x.mean()
    m = np.abs(x).max()
    return x * (peak / m) if m > 0 else x


def write_wav(path, x):
    pcm = np.clip(np.round(x * 32767), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    out_dir = sys.argv[1]
    os.makedirs(out_dir, exist_ok=True)
    for name, fn in ONESHOTS.items():
        x = normalise(fn(), ONESHOT_PEAK, remove_dc=False)
        write_wav(os.path.join(out_dir, name + ".wav"), x)
        print(f"{name:14s} {len(x) / SR:6.3f} s")
    for name, fn in MUSIC.items():
        x = fn()
        assert len(x) == LOOP_N
        # the mean is periodic too, so removing it keeps the loop seamless
        write_wav(os.path.join(out_dir, name + ".wav"), normalise(x, MUSIC_PEAK))
        print(f"{name:14s} {len(x) / SR:6.3f} s (loop)")


if __name__ == "__main__":
    main()
