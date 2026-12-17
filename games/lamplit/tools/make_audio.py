#!/usr/bin/env python3
"""LAMPLIT: synthesises every sound of the game (no recordings, no sound services) into
assets/sounds/ as 16-bit PCM WAV files, using only Python 3 and numpy.

    python3 games/lamplit/tools/make_audio.py [outdir] [--check]

What it makes (all mono; the engine's mixer pans, resamples and loops):
  SFX, 44.1 kHz, peaks at -6 dBFS (the game sets the relative volumes):
    ui_hover     a soft glassy tick (UI theme hover)
    ui_click     a small wooden click (UI theme click)
    tab          a short paper swish with a tiny tick (switching tabs)
    buy          one glass chime (lamp bought; the game shifts its pitch by tier)
    buy_big      a quick rising glass arpeggio (x100 / Max, or many at once)
    upgrade      two warm mallet notes and a sparkle (upgrade bought)
    milestone    a warm tuned bell (a lamp tier reached a milestone)
    strike_1..3  a match: scratch, pop, flare and crackle (three takes)
    cant_afford  a muted thunk
    dawn         a rising swell into a chord with bells (calling the Dawn)
    welcome      a gentle three-note chime ("While you were away")
    lamp_on      a soft gas "whoomp" (a lamp lights in the 3D harbour)
  Loops (seamless; about -16 LUFS):
    harbour_ambience  40 s, 22.05 kHz: water lapping at the quay, distant wind, the odd
                      creak of a mooring and a far bell buoy
    music_night       72 s, 24 kHz: a soft pad through eight chords in D major with
                      sparse plucked notes, generated from a fixed seed

How it stays clean:
  * every sound has an attack and a release envelope (no clicks at either end);
  * reverb is a Freeverb-style network (8 damped feedback combs + 4 allpasses), run on
    an impulse to get an impulse response, then applied by FFT convolution;
  * loops are rendered circularly: every event lies in [0, L) and whatever rings past
    the end (note tails, reverb) is folded back onto the start, the noise beds are made
    periodic in the frequency domain, so the last sample leads straight into the first;
  * loudness: an ITU-R BS.1770 style meter (K-weighting, 400 ms blocks, gating).

--check reads the files back and prints duration, peak, LUFS and the loop seams.
"""
import math
import os
import sys
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_OUT = os.path.join(HERE, "..", "assets", "sounds")

SR = 44100        # SFX
SR_MUSIC = 24000  # music loop
SR_AMB = 22050    # ambience loop
SFX_PEAK_DB = -6.0
LOOP_LUFS = -16.0
LOOP_MAX_PEAK_DB = -1.0


# ------------------------------------------------------------------------------ basics

def midi(m):
    return 440.0 * 2.0 ** ((m - 69) / 12.0)


def tvec(seconds, sr):
    return np.arange(int(round(seconds * sr))) / sr


def db(x):
    return 20.0 * math.log10(max(x, 1e-12))


def undb(d):
    return 10.0 ** (d / 20.0)


def edges(x, sr, attack=0.002, release=0.02):
    """Raised-cosine fade in and out so a sound starts and ends at zero."""
    x = x.copy()
    a = max(1, int(attack * sr))
    r = max(1, int(release * sr))
    if a < len(x):
        x[:a] *= 0.5 - 0.5 * np.cos(np.linspace(0, math.pi, a))
    if r < len(x):
        x[-r:] *= 0.5 + 0.5 * np.cos(np.linspace(0, math.pi, r))
    return x


def trim_tail(x, sr, floor_db=-52.0, release=0.08):
    """Cuts the silent end (below floor_db of the peak) and fades the new end."""
    peak = np.max(np.abs(x)) or 1.0
    above = np.nonzero(np.abs(x) > peak * undb(floor_db))[0]
    end = min(len(x), (above[-1] + int(release * sr) + 1) if len(above) else len(x))
    return edges(x[:end], sr, attack=0.0005, release=release)


def place(buf, start, x):
    """Adds x into buf at sample `start` (clipped to the buffer)."""
    if start >= len(buf):
        return
    n = min(len(x), len(buf) - start)
    buf[start:start + n] += x[:n]


def place_loop(buf, start, x):
    """Adds x into a loop buffer at `start`, wrapping whatever runs past the end."""
    n = len(buf)
    pos = start % n
    i = 0
    while i < len(x):
        k = min(len(x) - i, n - pos)
        buf[pos:pos + k] += x[i:i + k]
        i += k
        pos = 0


def smooth_band(freqs, lo, hi, order=4):
    """Magnitude of a soft band-pass (Butterworth-like skirts)."""
    f = np.maximum(freqs, 1e-3)
    g = np.ones_like(f)
    if lo:
        g *= 1.0 / np.sqrt(1.0 + (lo / f) ** (2 * order))
    if hi:
        g *= 1.0 / np.sqrt(1.0 + (f / hi) ** (2 * order))
    return g


def band_noise(n, sr, lo, hi, rng, tilt=0.0, order=2):
    """Noise filtered in the frequency domain: periodic over n samples, RMS 1.
    tilt < 0 darkens (dB per octave above 100 Hz)."""
    X = np.fft.rfft(rng.standard_normal(n))
    f = np.fft.rfftfreq(n, 1.0 / sr)
    mag = smooth_band(f, lo, hi, order)
    if tilt:
        mag *= (np.maximum(f, 20.0) / 100.0) ** (tilt / 6.02)
    y = np.fft.irfft(X * mag, n)
    return y / (np.sqrt(np.mean(y * y)) or 1.0)


def filt(x, sr, lo=None, hi=None, order=2, circular=False):
    """Zero-phase band filter of a whole sound by FFT: padded so nothing wraps, or
    circular for a loop (the filter's ringing runs on across the seam)."""
    n = len(x)
    m = n if circular else 1 << int(math.ceil(math.log2(n + sr // 2)))
    X = np.fft.rfft(x, m)
    f = np.fft.rfftfreq(m, 1.0 / sr)
    return np.fft.irfft(X * smooth_band(f, lo, hi, order), m)[:n]


def smoothed_random(n, sr, rate_hz, rng):
    """A random control signal (unit RMS) that changes about rate_hz times a second."""
    return band_noise(n, sr, None, rate_hz, rng, order=2)


# ------------------------------------------------------------------------------ reverb

_IR_CACHE = {}


def freeverb_ir(sr, seconds=3.0, room=0.82, damp=0.35, predelay=0.012):
    """Impulse response of a Freeverb-style network (Jezar's tunings scaled to sr):
    8 parallel feedback combs with one-pole damping in the loop, then 4 series allpasses."""
    key = (sr, seconds, room, damp, predelay)
    if key in _IR_CACHE:
        return _IR_CACHE[key]
    n = int(seconds * sr)
    scale = sr / 44100.0
    combs = [int(d * scale) for d in (1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617)]
    allpasses = [int(d * scale) for d in (556, 441, 341, 225)]
    feedback = room * 0.28 + 0.7
    d1 = damp * 0.4
    d2 = 1.0 - d1
    out = [0.0] * n
    for D in combs:
        buf = [0.0] * D
        store = 0.0
        idx = 0
        for i in range(n):
            y = buf[idx]
            store = y * d2 + store * d1
            buf[idx] = (1.0 if i == 0 else 0.0) + store * feedback
            idx += 1
            if idx == D:
                idx = 0
            out[i] += y
    for D in allpasses:
        buf = [0.0] * D
        idx = 0
        for i in range(n):
            b = buf[idx]
            x = out[i]
            out[i] = b - x
            buf[idx] = x + b * 0.5
            idx += 1
            if idx == D:
                idx = 0
    ir = np.array(out)
    # Fade the very end, add the pre-delay, take out the DC and the rumble.
    ir = edges(ir, sr, attack=0.0, release=min(0.4, seconds / 4))
    ir = np.concatenate([np.zeros(int(predelay * sr)), ir])
    ir = filt(ir, sr, lo=120.0, hi=9000.0, order=1)
    ir /= np.sqrt(np.sum(ir * ir)) or 1.0  # unit energy: wet level is comparable across sizes
    _IR_CACHE[key] = ir
    return ir


def reverb(x, sr, wet=0.25, seconds=2.5, room=0.8, damp=0.4, tail=None):
    """Dry + wet (linear FFT convolution); the result is longer by the whole tail (trim_tail
    later cuts where it has died away). `tail` is accepted for symmetry and ignored."""
    ir = freeverb_ir(sr, seconds, room, damp)
    tail = len(ir)
    m = 1 << int(math.ceil(math.log2(len(x) + len(ir))))
    w = np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(ir, m), m)[:len(x) + tail]
    y = np.zeros(len(x) + tail)
    y[:len(x)] += x
    return y + wet * w


def reverb_loop(x, sr, wet=0.25, seconds=3.0, room=0.82, damp=0.4):
    """Circular reverb for a loop: the tail of the end rings on into the start."""
    ir = freeverb_ir(sr, seconds, room, damp)
    n = len(x)
    assert len(ir) < n
    w = np.fft.irfft(np.fft.rfft(x) * np.fft.rfft(ir, n), n)
    return x + wet * w


# ------------------------------------------------------------------------------ loudness

def _biquad_response(b, a, w):
    z = np.exp(-1j * w)
    return (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)


def k_weight(x, sr):
    """BS.1770 K-weighting (the 48 kHz shelf and high-pass, evaluated at each bin's
    frequency), applied as a zero-phase magnitude in the frequency domain."""
    n = len(x)
    m = 1 << int(math.ceil(math.log2(n + sr)))
    f = np.fft.rfftfreq(m, 1.0 / sr)
    w = 2 * math.pi * f / 48000.0
    shelf = _biquad_response([1.53512485958697, -2.69169618940638, 1.19839281085285],
                             [1.0, -1.69065929318241, 0.73248077421585], w)
    hp = _biquad_response([1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621], w)
    return np.fft.irfft(np.fft.rfft(x, m) * np.abs(shelf * hp), m)[:n]


def lufs(x, sr, loop=False):
    """Integrated loudness (mono): 400 ms blocks, 75 % overlap, -70 LUFS absolute gate and
    the -10 LU relative gate. A loop is measured as it plays (wrapped)."""
    if loop:
        x = np.concatenate([x, x[: int(0.4 * sr)]])
    y = k_weight(x, sr)
    blk, hop = int(0.4 * sr), int(0.1 * sr)
    if len(y) < blk:
        ms = [np.mean(y * y)]
    else:
        ms = [np.mean(y[i:i + blk] ** 2) for i in range(0, len(y) - blk + 1, hop)]
    ms = np.array(ms)
    ld = -0.691 + 10 * np.log10(np.maximum(ms, 1e-20))
    ms = ms[ld > -70]
    if len(ms) == 0:
        return -99.0
    rel = -0.691 + 10 * math.log10(np.mean(ms)) - 10
    ld = -0.691 + 10 * np.log10(np.maximum(ms, 1e-20))
    ms = ms[ld > rel]
    return -0.691 + 10 * math.log10(np.mean(ms))


def peak_normalize(x, peak_db):
    p = np.max(np.abs(x)) or 1.0
    return x * (undb(peak_db) / p)


def soft_ceiling(x, ceiling):
    """Leaves everything under 70 % of the ceiling alone and rounds peaks off smoothly."""
    t = 0.7 * ceiling
    a = np.abs(x)
    over = a > t
    y = x.copy()
    y[over] = np.sign(x[over]) * (t + (ceiling - t) * np.tanh((a[over] - t) / (ceiling - t)))
    return y


def loudness_normalize(x, sr, target=LOOP_LUFS, max_peak_db=LOOP_MAX_PEAK_DB, loop=True):
    x = x * undb(target - lufs(x, sr, loop))
    ceiling = undb(max_peak_db)
    if np.max(np.abs(x)) > ceiling:
        x = soft_ceiling(x, ceiling)
        x = x * undb(target - lufs(x, sr, loop))  # (barely moves: only peaks were touched)
        x = np.clip(x, -ceiling, ceiling)
    return x


# ------------------------------------------------------------------------------ output

def write_wav(path, x, sr, rng):
    """16-bit PCM mono with TPDF dither."""
    d = (rng.random(len(x)) - rng.random(len(x))) / 32768.0
    y = np.clip(np.round((x + d) * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(y.tobytes())


def read_wav(path):
    with wave.open(path, "rb") as w:
        sr, ch, sw, n = w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()
        data = np.frombuffer(w.readframes(n), dtype="<i2").astype(np.float64) / 32768.0
    if ch > 1:
        data = data.reshape(-1, ch).mean(axis=1)
    return data, sr, ch, sw


# ------------------------------------------------------------------------------ voices

def release_fade(t, seconds=None):
    """1 until the last `seconds` of t (default a quarter of it, at most 0.4 s), then a
    raised-cosine fade to 0: notes rendered for a fixed time never end on a cut."""
    dur = t[-1] + (t[1] - t[0])
    r = min(dur * 0.25, 0.4) if seconds is None else seconds
    x = np.clip((dur - t) / r, 0.0, 1.0)
    return 0.5 - 0.5 * np.cos(math.pi * x)


def partials(t, f0, parts, attack=0.002, rng=None, beat=0.0):
    """Sum of decaying sines: parts = [(ratio, amp, tau_seconds), ...]. `beat` adds a
    slightly detuned twin per partial (Hz) for a slow shimmer. Fades out at the end."""
    y = np.zeros_like(t)
    rng = rng or np.random.default_rng(1)
    for ratio, amp, tau in parts:
        f = f0 * ratio
        if f >= 0.45 * (1.0 / (t[1] - t[0])):
            continue
        ph = rng.random() * 2 * math.pi
        e = amp * np.exp(-t / tau)
        y += e * np.sin(2 * math.pi * f * t + ph)
        if beat:
            y += 0.5 * e * np.sin(2 * math.pi * (f + beat * ratio ** 0.5) * t + ph * 1.7)
    return y * (1.0 - np.exp(-t / attack)) * release_fade(t)


GLASS = [(1.0, 1.0, 1.0), (2.0, 0.14, 0.55), (2.32, 0.26, 0.45), (4.25, 0.10, 0.22), (6.63, 0.04, 0.12)]


def glass(f0, dur, sr, decay=1.0, bright=1.0, seed=1):
    t = tvec(dur, sr)
    parts = [(r, a * (bright if r > 1 else 1.0), tau * decay) for r, a, tau in GLASS]
    return partials(t, f0, parts, attack=0.0012, rng=np.random.default_rng(seed), beat=1.1)


# A tuned church-style bell (prime = f0): hum, prime, tierce, quint, nominal and up.
WARM_BELL = [(0.5, 0.55, 3.6), (1.0, 0.6, 2.6), (1.2, 0.32, 2.0), (1.5, 0.18, 1.6), (2.0, 0.42, 1.4),
             (2.52, 0.12, 0.9), (3.0, 0.12, 0.7), (4.07, 0.05, 0.4)]


def warm_bell(f0, dur, sr, seed=2):
    t = tvec(dur, sr)
    y = partials(t, f0, WARM_BELL, attack=0.002, rng=np.random.default_rng(seed), beat=0.7)
    # The clapper: a few milliseconds of soft noise.
    rng = np.random.default_rng(seed + 10)
    tick = filt(rng.standard_normal(int(0.02 * sr)), sr, 1500, 4500) * np.exp(-np.arange(int(0.02 * sr)) / (0.003 * sr))
    place(y, 0, 0.08 * tick / (np.max(np.abs(tick)) or 1))
    return y


MALLET = [(1.0, 1.0, 0.55), (3.93, 0.18, 0.12), (9.2, 0.05, 0.04), (2.0, 0.10, 0.3)]


def mallet(f0, dur, sr, seed=3):
    t = tvec(dur, sr)
    return partials(t, f0, MALLET, attack=0.0015, rng=np.random.default_rng(seed), beat=0.6)


def pluck(f0, dur, sr, vel=1.0, seed=4):
    """A soft plucked string / felt-piano tone: harmonics that die faster the higher
    they are, a touch of inharmonicity, brighter when played harder."""
    t = tvec(dur, sr)
    rng = np.random.default_rng(seed)
    y = np.zeros_like(t)
    for k in range(1, 11):
        f = f0 * k * (1.0 + 0.00035 * k * k)
        if f > 0.42 * sr:
            break
        amp = (1.0 / k ** 1.25) * (0.55 + 0.45 * vel) ** (k - 1)
        tau = 1.9 / (1.0 + 0.55 * (k - 1))
        y += amp * np.exp(-t / tau) * np.sin(2 * math.pi * f * t + rng.random() * 0.3)
    y *= (1.0 - np.exp(-t / 0.004)) * release_fade(t)
    # Felt on string: a very short, dark noise touch.
    n = int(0.03 * sr)
    touch = filt(rng.standard_normal(n), sr, 200, 2500) * np.exp(-np.arange(n) / (0.006 * sr))
    place(y, 0, 0.04 * vel * touch / (np.max(np.abs(touch)) or 1))
    return y * vel


def pad_note(f0, dur, sr, attack, release, seed=5, harmonics=8, bright=1.0):
    """A warm pad note: three slightly detuned voices of a soft, mostly-odd spectrum,
    a slow raised-cosine swell in and out."""
    t = tvec(dur, sr)
    rng = np.random.default_rng(seed)
    y = np.zeros_like(t)
    for cents in (-5.0, 0.0, 4.0):
        f1 = f0 * 2 ** (cents / 1200)
        vib = 0.0015 * np.sin(2 * math.pi * (0.13 + 0.05 * rng.random()) * t + rng.random() * 6.28)
        for k in range(1, harmonics + 1):
            if f1 * k > 0.42 * sr:
                break
            amp = (1.0 / k ** 1.7) * (1.0 if k % 2 else 0.55) * (bright ** (k - 1))
            phase = 2 * math.pi * f1 * k * (t + np.cumsum(vib) / sr)
            y += amp * np.sin(phase + rng.random() * 6.28)
    env = np.ones_like(t)
    a, r = int(attack * sr), int(release * sr)
    env[:a] = 0.5 - 0.5 * np.cos(np.linspace(0, math.pi, a))
    env[-r:] *= 0.5 + 0.5 * np.cos(np.linspace(0, math.pi, r))
    return y * env / 3.0


# ------------------------------------------------------------------------------ SFX

def sfx_hover():
    t = tvec(0.08, SR)
    y = partials(t, 2350.0, [(1.0, 1.0, 0.012), (2.32, 0.25, 0.006)], attack=0.0008)
    rng = np.random.default_rng(11)
    n = int(0.004 * SR)
    place(y, 0, 0.15 * filt(rng.standard_normal(n), SR, 3000, 9000) * np.linspace(1, 0, n))
    return reverb(y, SR, wet=0.12, seconds=0.6, room=0.5, damp=0.5, tail=0.12)


def sfx_click():
    t = tvec(0.12, SR)
    y = partials(t, 820.0, [(1.0, 1.0, 0.018), (2.7, 0.45, 0.008), (5.1, 0.15, 0.004)], attack=0.0006)
    y += 0.5 * partials(t, 190.0, [(1.0, 1.0, 0.025)], attack=0.001)
    rng = np.random.default_rng(12)
    n = int(0.003 * SR)
    place(y, 0, 0.35 * filt(rng.standard_normal(n), SR, 1500, 7000) * np.linspace(1, 0, n))
    return reverb(y, SR, wet=0.10, seconds=0.6, room=0.5, damp=0.5, tail=0.12)


def sfx_tab():
    dur = 0.2
    n = int(dur * SR)
    rng = np.random.default_rng(13)
    t = np.arange(n) / SR
    # A swish: two noise bands crossfading upward.
    lo = band_noise(n, SR, 900, 2600, rng)
    hi = band_noise(n, SR, 2600, 5500, rng)
    x = np.clip(t / 0.11, 0, 1)
    env = (t / 0.03).clip(0, 1) ** 2 * np.exp(-np.maximum(t - 0.03, 0) / 0.045)
    y = env * ((1 - x) * lo + x * 0.7 * hi) * 0.25
    # and a tiny paper tick at the end of the swish.
    tick = partials(tvec(0.05, SR), 1500.0, [(1.0, 1.0, 0.008), (2.4, 0.3, 0.004)])
    place(y, int(0.035 * SR), 0.5 * tick)
    return reverb(y, SR, wet=0.12, seconds=0.6, room=0.5, damp=0.5, tail=0.12)


def sfx_buy():
    # E5 glass chime with a soft octave-below body.
    y = glass(midi(76), 1.5, SR, decay=0.9, seed=21)
    y += 0.18 * glass(midi(64), 1.5, SR, decay=0.6, bright=0.4, seed=22)
    return reverb(y, SR, wet=0.28, seconds=1.8, room=0.75, damp=0.45, tail=0.9)


def sfx_buy_big():
    notes = [76, 80, 83, 88]  # E5 G#5 B5 E6
    y = np.zeros(int(2.2 * SR))
    for k, m in enumerate(notes):
        place(y, int(k * 0.065 * SR), (0.85 + 0.05 * k) * glass(midi(m), 1.8, SR, decay=0.8 + 0.1 * k, seed=30 + k))
    # A soft sparkle: a few high glints.
    rng = np.random.default_rng(39)
    for k in range(6):
        m = rng.choice([88, 90, 92, 95, 97, 100])
        place(y, int((0.25 + 0.07 * k + 0.02 * rng.random()) * SR), 0.12 * glass(midi(m), 0.5, SR, decay=0.3, seed=40 + k))
    y += 0.2 * filt(np.pad(glass(midi(64), 1.6, SR, decay=0.8, bright=0.3, seed=38), (0, len(y) - int(1.6 * SR))), SR, None, 2000)
    return reverb(y, SR, wet=0.32, seconds=2.2, room=0.8, damp=0.45, tail=1.2)


def sfx_upgrade():
    y = np.zeros(int(2.0 * SR))
    place(y, 0, mallet(midi(69), 1.6, SR, seed=50))              # A4
    place(y, int(0.11 * SR), 1.05 * mallet(midi(76), 1.6, SR, seed=51))  # E5
    place(y, int(0.11 * SR), 0.25 * glass(midi(88), 1.2, SR, decay=0.5, seed=52))
    # A shimmer of filtered noise rising behind the second note.
    n = int(0.6 * SR)
    rng = np.random.default_rng(53)
    t = np.arange(n) / SR
    sh = band_noise(n, SR, 4000, 11000, rng) * (t / 0.12).clip(0, 1) * np.exp(-t / 0.18) * 0.05
    place(y, int(0.08 * SR), sh)
    return reverb(y, SR, wet=0.3, seconds=2.0, room=0.78, damp=0.45, tail=1.2)


def sfx_milestone():
    y = warm_bell(midi(67), 4.2, SR, seed=60)   # G4
    # A second, softer bell a fifth up just after.
    second = 0.4 * warm_bell(midi(74), 3.0, SR, seed=61)
    place(y, int(0.16 * SR), second)
    return reverb(y, SR, wet=0.38, seconds=3.0, room=0.85, damp=0.4, tail=1.8)


def sfx_strike(seed):
    rng = np.random.default_rng(seed)
    dur = 1.15
    n = int(dur * SR)
    t = np.arange(n) / SR
    y = np.zeros(n)
    # Scratch: rough noise along the striker, the pitch rising as the head speeds up.
    s_len = 0.10 + 0.04 * rng.random()
    s_n = int(s_len * SR)
    ts = t[:s_n]
    a = band_noise(s_n, SR, 1200, 3500, rng)
    b = band_noise(s_n, SR, 3000, 8000, rng)
    x = ts / s_len
    rough = np.abs(smoothed_random(s_n, SR, 260 + 120 * rng.random(), rng))
    s_env = (ts / 0.008).clip(0, 1) * (0.6 + 0.4 * x) * (1 - x ** 6)
    place(y, 0, 0.45 * s_env * rough * ((1 - x) * a + x * b))
    ign = int((s_len - 0.01) * SR)
    # The head catches: a small pop.
    pn = int(0.006 * SR)
    pop = filt(rng.standard_normal(pn), SR, 800, 9000) * np.exp(-np.arange(pn) / (0.0012 * SR))
    place(y, ign, 0.7 * pop / (np.max(np.abs(pop)) or 1))
    # Flare: a dark rush and a brighter hiss that dies down to the burn.
    f_n = n - ign
    tf = np.arange(f_n) / SR
    dark = band_noise(f_n, SR, 90, 700, rng, order=2)
    mid = band_noise(f_n, SR, 700, 3000, rng, order=2)
    hiss = band_noise(f_n, SR, 3000, 9000, rng, order=2)
    e_dark = (tf / 0.035).clip(0, 1) ** 1.5 * np.exp(-tf / 0.32)
    e_mid = (tf / 0.015).clip(0, 1) * np.exp(-tf / 0.12)
    e_hiss = (tf / 0.01).clip(0, 1) * (0.25 + 0.75 * np.exp(-tf / 0.08)) * np.exp(-tf / 0.55)
    flare = 0.55 * e_dark * dark + 0.35 * e_mid * mid + 0.10 * e_hiss * hiss
    # Crackle: sparse little snaps, fewer as it settles.
    for _ in range(int(10 + 6 * rng.random())):
        at = rng.exponential(0.18)
        if at > 0.8:
            continue
        cn = int(0.003 * SR)
        c = filt(rng.standard_normal(cn), SR, 1500, 8000) * np.exp(-np.arange(cn) / (0.0006 * SR))
        place(flare, int(at * SR), 0.25 * math.exp(-at / 0.35) * c / (np.max(np.abs(c)) or 1))
    place(y, ign, flare)
    y = edges(y, SR, attack=0.001, release=0.15)
    return reverb(y, SR, wet=0.12, seconds=0.9, room=0.6, damp=0.5, tail=0.25)


def sfx_cant_afford():
    t = tvec(0.32, SR)
    f = 150.0 * np.exp(-t / 0.06) + 92.0 * (1 - np.exp(-t / 0.06))
    ph = 2 * math.pi * np.cumsum(f) / SR
    y = np.sin(ph) * np.exp(-t / 0.075) * (1 - np.exp(-t / 0.002))
    y += 0.28 * partials(t, 300.0, [(1.0, 1.0, 0.028), (1.9, 0.4, 0.015)], attack=0.001)
    rng = np.random.default_rng(70)
    n = len(t)
    y += 0.2 * band_noise(n, SR, 80, 600, rng) * np.exp(-t / 0.018) * (1 - np.exp(-t / 0.002))
    y = filt(y, SR, 40, 1800)
    return reverb(y, SR, wet=0.08, seconds=0.6, room=0.5, damp=0.6, tail=0.15)


def sfx_dawn():
    dur = 7.5
    n = int(dur * SR)
    t = np.arange(n) / SR
    rng = np.random.default_rng(80)
    y = np.zeros(n)
    # The swell: a D major add9 chord growing brighter, peaking at about 3.6 s.
    peak = 3.6
    swell = np.where(t < peak, (t / peak) ** 1.6, np.exp(-(t - peak) / 1.6))
    for k, m in enumerate([50, 57, 62, 66, 69, 76]):  # D3 A3 D4 F#4 A4 E5
        note = pad_note(midi(m), dur, SR, attack=0.05, release=0.6, seed=81 + k, harmonics=7, bright=0.85)
        y += (0.5 if m < 55 else 0.35) * note
    y *= swell
    # Air rising through the swell: noise bands that take over one another upward.
    bands = [(200, 600), (500, 1400), (1200, 3200), (3000, 8000)]
    for k, (lo, hi) in enumerate(bands):
        c = peak * (0.45 + 0.17 * k)
        e = np.exp(-((t - c) / 0.9) ** 2)
        y += 0.025 * e * band_noise(n, SR, lo, hi, rng)
    # Bells as the light breaks.
    for k, m in enumerate([74, 78, 81, 86, 88]):  # D5 F#5 A5 D6 E6
        place(y, int((peak - 0.15 + 0.17 * k) * SR), 0.32 * glass(midi(m), 2.6, SR, decay=1.3, seed=90 + k))
    place(y, int((peak - 0.1) * SR), 0.45 * warm_bell(midi(62), 3.8, SR, seed=96))
    y = edges(y, SR, attack=0.01, release=1.0)
    return reverb(y, SR, wet=0.4, seconds=3.2, room=0.88, damp=0.35, tail=2.2)


def sfx_welcome():
    y = np.zeros(int(3.2 * SR))
    # A soft G major 7 bed under a three-note chime.
    for k, m in enumerate([55, 62, 66, 71]):
        place(y, 0, 0.12 * pad_note(midi(m), 2.6, SR, attack=0.35, release=1.6, seed=100 + k, harmonics=6, bright=0.7))
    for k, m in enumerate([81, 78, 86]):  # A5 F#5 D6
        place(y, int((0.05 + 0.24 * k) * SR), (0.55 if k < 2 else 0.65) * glass(midi(m), 2.2, SR, decay=1.1, seed=110 + k))
    return reverb(y, SR, wet=0.35, seconds=2.6, room=0.84, damp=0.4, tail=1.5)


def sfx_lamp_on():
    dur = 1.1
    n = int(dur * SR)
    t = np.arange(n) / SR
    rng = np.random.default_rng(120)
    low = band_noise(n, SR, 40, 320, rng)
    mid = band_noise(n, SR, 300, 1400, rng)
    y = 0.6 * low * (t / 0.08).clip(0, 1) ** 1.5 * np.exp(-t / 0.3)
    y += 0.25 * mid * (t / 0.05).clip(0, 1) * np.exp(-t / 0.12)
    f = 55.0 + 25.0 * (1 - np.exp(-t / 0.08))
    y += 0.45 * np.sin(2 * math.pi * np.cumsum(f) / SR) * (t / 0.03).clip(0, 1) * np.exp(-t / 0.22)
    y = edges(y, SR, attack=0.002, release=0.2)
    return reverb(y, SR, wet=0.1, seconds=0.9, room=0.6, damp=0.55, tail=0.3)


# ------------------------------------------------------------------------------ loops

def ambience(seconds=40.0, sr=SR_AMB):
    n = int(seconds * sr)
    t = np.arange(n) / sr
    rng = np.random.default_rng(200)
    buf = np.zeros(n)

    # Water: a quiet bed, plus laps against the quay (each a short swell of noise that
    # fizzes a little as it falls back). Envelopes are built in a loop buffer.
    bed = band_noise(n, sr, 70, 900, rng, tilt=-3.0)
    bed_lfo = 0.75 + 0.25 * np.sin(2 * math.pi * 3 * t / seconds + 0.4) * np.sin(2 * math.pi * 5 * t / seconds)
    buf += 0.10 * bed * bed_lfo
    lap_env = np.zeros(n)
    fizz_env = np.zeros(n)
    at = 0.4
    while at < seconds:
        strength = 0.55 + 0.45 * rng.random()
        rise, fall = 0.18 + 0.15 * rng.random(), 0.7 + 0.6 * rng.random()
        ln = int((rise + fall * 4) * sr)
        tl = np.arange(ln) / sr
        e = np.where(tl < rise, np.sin(0.5 * math.pi * tl / rise) ** 2, np.exp(-(tl - rise) / fall))
        place_loop(lap_env, int(at * sr), strength * e)
        fz = np.where(tl < rise * 1.3, 0.0, np.exp(-(tl - rise * 1.3) / (fall * 0.5))) * (1 - np.exp(-np.maximum(tl - rise * 1.3, 0) / 0.04))
        place_loop(fizz_env, int(at * sr), strength * fz)
        at += 1.0 + 1.8 * rng.random()
    slosh = band_noise(n, sr, 120, 650, rng, tilt=-2.0)
    wash = band_noise(n, sr, 450, 1800, rng)
    fizz = band_noise(n, sr, 1800, 6500, rng)
    buf += 0.30 * lap_env * slosh + 0.12 * lap_env * wash + 0.05 * fizz_env * fizz

    # Distant wind: a soft band that breathes slowly, with a faint hollow whistle.
    wind = band_noise(n, sr, 180, 900, rng, tilt=-2.0)
    gust = 0.55 + 0.3 * np.sin(2 * math.pi * 2 * t / seconds + 1.3) + 0.15 * np.sin(2 * math.pi * 7 * t / seconds + 0.2)
    buf += 0.08 * wind * gust
    whistle = band_noise(n, sr, 620, 760, rng, order=6)
    buf += 0.02 * whistle * np.clip(np.sin(2 * math.pi * 3 * t / seconds + 2.0), 0, 1) ** 2

    # Creaks: a mooring rope / hull rubbing, made of stick-slip pulses through a few
    # wooden resonances, the pulse rate gliding.
    def creak(length, rate0, rate1, seed):
        r = np.random.default_rng(seed)
        cn = int(length * sr)
        tc = np.arange(cn) / sr
        rate = rate0 + (rate1 - rate0) * (tc / length) + 6 * np.sin(2 * math.pi * 1.3 * tc)
        phase = np.cumsum(rate) / sr
        pulses = np.zeros(cn)
        idx = np.nonzero(np.diff(np.floor(phase)) > 0)[0]
        pulses[idx] = 0.6 + 0.4 * r.random(len(idx))
        mn = int(0.06 * sr)
        tm = np.arange(mn) / sr
        modes = sum(a * np.exp(-tm / d) * np.sin(2 * math.pi * f * tm) for f, a, d in
                    ((310 * (0.9 + 0.2 * r.random()), 1.0, 0.012), (780, 0.6, 0.008), (1650, 0.3, 0.004), (2900, 0.12, 0.003)))
        m = 1 << int(math.ceil(math.log2(cn + mn)))
        c = np.fft.irfft(np.fft.rfft(pulses, m) * np.fft.rfft(modes, m), m)[:cn]
        env = np.sin(math.pi * tc / length) ** 1.5
        c = c * env
        return c / (np.max(np.abs(c)) or 1)

    for at, ln, r0, r1, a, s in ((6.5, 1.3, 38, 62, 0.07, 1), (21.0, 0.9, 55, 40, 0.05, 2), (33.5, 1.6, 30, 52, 0.06, 3)):
        place_loop(buf, int(at * sr), a * creak(ln, r0, r1, 300 + s))

    # A boat's hull knocking softly against a fender.
    for at in (13.2, 13.55, 28.4):
        kn = int(0.25 * sr)
        tk = np.arange(kn) / sr
        k = np.sin(2 * math.pi * 120 * tk) * np.exp(-tk / 0.04) + 0.5 * np.sin(2 * math.pi * 245 * tk) * np.exp(-tk / 0.025)
        k *= 1 - np.exp(-tk / 0.002)
        place_loop(buf, int(at * sr), 0.06 * k)

    # A bell buoy far out on the water: one dull, dark stroke a loop.
    bell = warm_bell(midi(71), 5.0, sr, seed=310)
    bell = filt(bell, sr, None, 1800, order=1)
    place_loop(buf, int(17.0 * sr), 0.03 * bell / np.max(np.abs(bell)))

    buf -= np.mean(buf)
    buf = reverb_loop(buf, sr, wet=0.18, seconds=1.8, room=0.7, damp=0.55)
    return loudness_normalize(buf, sr)


CHORDS = [  # eight chords in D major, 9 s each (three 4/4 bars at 80 bpm)
    [50, 57, 61, 64, 66],  # Dmaj9
    [47, 54, 57, 61, 62],  # Bm9
    [43, 50, 54, 59, 64],  # Gmaj7(13)
    [45, 52, 57, 59, 62],  # Asus4(add9)
    [40, 52, 59, 62, 66],  # Em9
    [43, 50, 54, 57, 59],  # Gmaj9
    [42, 50, 57, 64, 66],  # D/F#
    [45, 50, 55, 59, 64],  # A9sus4 -> back to D
]
PENTATONIC = [62, 64, 66, 69, 71]  # D E F# A B


def music(seconds=72.0, sr=SR_MUSIC):
    n = int(seconds * sr)
    rng = np.random.default_rng(400)
    pad = np.zeros(n)
    plucks = np.zeros(n)
    span = seconds / len(CHORDS)
    eighth = span / 24.0
    last_pitch = 74
    for c, chord in enumerate(CHORDS):
        start = int(c * span * sr)
        # Pad: each chord swells in over 3 s, holds, and fades for 4.5 s into the next.
        for k, m in enumerate(chord):
            amp = 0.55 if k == 0 else 0.32
            note = pad_note(midi(m), span + 4.5, sr, attack=3.0, release=4.5, seed=500 + c * 10 + k,
                            harmonics=6 if k == 0 else 8, bright=0.8)
            place_loop(pad, start, amp * note)
        # A soft sub on the root an octave down.
        root = chord[0] - 12 if chord[0] >= 45 else chord[0]
        tb = tvec(span + 4.5, sr)
        sub = np.sin(2 * math.pi * midi(root) * tb) * np.minimum(1, tb / 2.5) * np.minimum(1, (span + 4.5 - tb) / 4.5)
        place_loop(pad, start, 0.12 * sub)
        # Plucks: sparse, on a loose eighth-note grid, wandering over the chord's tones
        # and the pentatonic scale in the upper register.
        tones = sorted({m2 for m in chord[1:] + PENTATONIC for m2 in (m + 12, m + 24) if 69 <= m2 <= 88})
        slots = [s for s in range(24) if rng.random() < (0.42 if s % 4 == 0 else 0.16 if s % 2 == 0 else 0.07)]
        if c % 2 == 1:
            slots = slots[: max(3, len(slots) - 2)]  # breathe every other chord
        for s in slots:
            i = int(np.argmin([abs(m - last_pitch) for m in tones]))
            i = int(np.clip(i + rng.choice([-2, -1, -1, 0, 1, 1, 2]), 0, len(tones) - 1))
            pitch = tones[i]
            last_pitch = pitch
            vel = 0.45 + 0.4 * rng.random() * (1.0 if s % 4 == 0 else 0.7)
            at = int((c * span + s * eighth + 0.012 * rng.standard_normal()) * sr)
            place_loop(plucks, at, 0.50 * pluck(midi(pitch), 3.2, sr, vel, seed=int(rng.integers(1 << 30))))
            if rng.random() < 0.18:  # now and then a soft lower third / sixth with it
                below = pitch - (3 if rng.random() < 0.5 else 5)
                place_loop(plucks, at + int(0.02 * sr), 0.26 * pluck(midi(below), 3.0, sr, vel * 0.8, seed=int(rng.integers(1 << 30))))
    pad = filt(pad, sr, 35, 5000, order=1, circular=True)
    print(f"  music: pad {db(np.sqrt(np.mean(pad ** 2))):.1f} dB, plucks {db(np.sqrt(np.mean(plucks ** 2))):.1f} dB (RMS, before reverb)")
    mix = reverb_loop(pad, sr, wet=0.35, seconds=3.4, room=0.86, damp=0.45)
    mix += reverb_loop(plucks, sr, wet=0.55, seconds=3.4, room=0.86, damp=0.45)
    mix -= np.mean(mix)
    return loudness_normalize(mix, sr)


# ------------------------------------------------------------------------------ main

SFX = {
    "ui_hover": sfx_hover,
    "ui_click": sfx_click,
    "tab": sfx_tab,
    "buy": sfx_buy,
    "buy_big": sfx_buy_big,
    "upgrade": sfx_upgrade,
    "milestone": sfx_milestone,
    "strike_1": lambda: sfx_strike(61),
    "strike_2": lambda: sfx_strike(62),
    "strike_3": lambda: sfx_strike(63),
    "cant_afford": sfx_cant_afford,
    "dawn": sfx_dawn,
    "welcome": sfx_welcome,
    "lamp_on": sfx_lamp_on,
}
LOOPS = {"harbour_ambience": (ambience, SR_AMB), "music_night": (music, SR_MUSIC)}


def seam_report(x, sr):
    """How the end joins the start, judged against the rest of the loop: the sample step
    across the seam vs the steps everywhere (99th percentile), and the change of spectrum
    and level from the 0.5 s before the seam to the 0.5 s after it vs the same change at
    every other half second of the loop (the seam should look like any other moment)."""
    steps = np.abs(np.diff(x))
    jump = abs(x[0] - x[-1])
    w = int(0.5 * sr)
    win = np.hanning(w)
    starts = list(range(0, len(x) - w + 1, w))
    spectra = [np.abs(np.fft.rfft(x[s:s + w] * win)) for s in starts]
    levels = [db(math.sqrt(np.mean(x[s:s + w] ** 2))) for s in starts]
    def sim(a, b):
        return float(np.dot(a, b) / (np.linalg.norm(a) * np.linalg.norm(b) or 1))
    inner_sim = [sim(spectra[i], spectra[i + 1]) for i in range(len(spectra) - 1)]
    inner_lvl = [abs(levels[i + 1] - levels[i]) for i in range(len(levels) - 1)]
    seam_sim = sim(spectra[-1], spectra[0])
    seam_lvl = abs(levels[0] - levels[-1])
    return {
        "jump": jump, "p99": float(np.percentile(steps, 99)),
        "sim": seam_sim, "sim_p5": float(np.percentile(inner_sim, 5)),
        "lvl": seam_lvl, "lvl_p95": float(np.percentile(inner_lvl, 95)),
    }


def check(out):
    ok = True
    total = 0
    print(f"{'file':26} {'rate':>6} {'ch':>2} {'secs':>6} {'KB':>6} {'peak dBFS':>9} {'LUFS':>6}  notes")
    for name in list(SFX) + list(LOOPS):
        path = os.path.join(out, name + ".wav")
        x, sr, ch, sw = read_wav(path)
        size = os.path.getsize(path)
        total += size
        pk = db(np.max(np.abs(x)))
        clipped = int(np.sum(np.abs(x) >= 32767 / 32768))
        note = ""
        if sw != 2:
            note += " NOT 16-bit"
            ok = False
        if clipped:
            note += f" CLIPPED {clipped}"
            ok = False
        if name in LOOPS:
            r = seam_report(x, sr)
            note += (f"seam: step {r['jump']:.4f} (99% of steps < {r['p99']:.4f}); spectrum match {r['sim']:.3f} "
                     f"(5th pct elsewhere {r['sim_p5']:.3f}); level change {r['lvl']:.1f} dB (95th pct elsewhere {r['lvl_p95']:.1f})")
            if r["jump"] > r["p99"] or r["sim"] < r["sim_p5"] or r["lvl"] > r["lvl_p95"]:
                note += " BAD SEAM"
                ok = False
        else:
            head, tail = abs(x[0]), np.max(np.abs(x[-int(0.002 * sr):]))
            note += f"starts {head:.4f}, ends {tail:.5f}"
            if head > 0.01 or tail > 0.002:
                note += " CLICK?"
                ok = False
        print(f"{name + '.wav':26} {sr:6d} {ch:2d} {len(x) / sr:6.2f} {size / 1024:6.0f} {pk:9.2f} {lufs(x, sr, name in LOOPS):6.1f}  {note}")
    print(f"total {total / 1024 / 1024:.2f} MB")
    return ok


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = os.path.abspath(args[0] if args else DEFAULT_OUT)
    if "--check" in sys.argv:
        sys.exit(0 if check(out) else 1)
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(9)
    for name, fn in SFX.items():
        x = trim_tail(fn(), SR)
        x = peak_normalize(x, SFX_PEAK_DB)
        write_wav(os.path.join(out, name + ".wav"), x, SR, rng)
        print(f"{name}.wav  {len(x) / SR:.2f} s")
    for name, (fn, sr) in LOOPS.items():
        x = fn()
        write_wav(os.path.join(out, name + ".wav"), x, sr, rng)
        print(f"{name}.wav  {len(x) / sr:.2f} s  {lufs(x, sr, True):.1f} LUFS")
    sys.exit(0 if check(out) else 1)


if __name__ == "__main__":
    main()
