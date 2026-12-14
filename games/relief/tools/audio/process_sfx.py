#!/usr/bin/env python3
"""process_sfx.py RAWDIR OUTDIR: turns the picked ElevenLabs takes into the game's WAVs.
One-shots: trim silence, short fade, peak -3 dBFS (matches the old placeholders), 44.1k mono s16.
Music: 42 s take folded into a seamless 36 s loop (6 s crossfade), mean about -19 dB, peak -6 dBFS.
Ambience: generated as loops, kept whole, gentle level."""
import os, subprocess, sys
import numpy as np

RAW, OUT = sys.argv[1], sys.argv[2]
SR = 44100
os.makedirs(OUT, exist_ok=True)

def load(name):
    raw = subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-i", os.path.join(RAW, name + ".mp3"),
                          "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).copy()

def save(name, x):
    x = np.clip(x, -1, 1)
    pcm = (x * 32767).astype("<i2").tobytes()
    subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-f", "s16le", "-ar", str(SR), "-ac", "1", "-i", "-",
                    "-c:a", "pcm_s16le", os.path.join(OUT, name + ".wav")], input=pcm, check=True)

def db(v): return 10 ** (v / 20)

def trim(x, thr_db=-45, pre=0.004, tail_db=-55, max_len=None):
    a = np.abs(x); peak = a.max() + 1e-9
    on = np.nonzero(a > peak * db(thr_db - 0))[0]
    start = max(0, on[0] - int(pre * SR)) if len(on) else 0
    loud = np.nonzero(a > peak * db(tail_db))[0]
    end = loud[-1] + 1 if len(loud) else len(x)
    y = x[start:end]
    if max_len: y = y[:int(max_len * SR)]
    return y

def fade(y, fin=0.002, fout=0.03):
    y = y.copy(); n = min(len(y), int(fout * SR)); m = min(len(y), int(fin * SR))
    if n: y[-n:] *= np.linspace(1, 0, n)
    if m: y[:m] *= np.linspace(0, 1, m)
    return y

def peak(y, to=-3.0): return y * (db(to) / (np.abs(y).max() + 1e-9))

def shot(out, take, max_len=None, thr=-30, pitch=1.0, fout=0.03):
    y = load(take)
    y = trim(y, thr, max_len=max_len)
    if pitch != 1.0:  # resample: lower pitch, longer
        idx = np.arange(0, len(y) - 1, pitch); y = np.interp(idx, np.arange(len(y)), y).astype(np.float32)
    save(out, peak(fade(y, fout=fout)))

def knocks(out, take_a, take_b, n, gap=0.45):
    a = peak(fade(trim(load(take_a), -30, max_len=0.4)), 0)
    b = peak(fade(trim(load(take_b), -30, max_len=0.4)), 0)
    total = np.zeros(int((gap * (n - 1) + 0.5) * SR), np.float32)
    rng = np.random.default_rng(n)
    for i in range(n):
        k = a if i % 2 == 0 else b
        g = 1.0 - 0.08 * rng.random()
        s = int(i * gap * SR + rng.integers(-200, 200)) if i else 0
        total[s:s + len(k)] += k[:len(total) - s] * g
    save(out, peak(total))

def loop(out, take, length=36.0, xf=6.0, mean_db=-19.0, peak_db=-6.0):
    x = load(take)
    L, X = int(length * SR), int(xf * SR)
    x = x[:L + X]
    y = x[:L].copy()
    t = np.linspace(0, 1, X, dtype=np.float32)
    y[:X] = x[:X] * np.sqrt(t) + x[L:L + X] * np.sqrt(1 - t)  # tail blends into head
    rms = np.sqrt(np.mean(y ** 2)) + 1e-9
    y *= db(mean_db) / rms
    p = np.abs(y).max()
    if p > db(peak_db):  # soft limit the few peaks rather than drop the whole bed
        k = db(peak_db)
        y = np.where(np.abs(y) > k * 0.7, np.sign(y) * (k * 0.7 + (k * 0.3) * np.tanh((np.abs(y) - k * 0.7) / (k * 0.3))), y)
    save(out, y.astype(np.float32))

def amb(out, take, mean_db=-26.0):
    y = load(take); rms = np.sqrt(np.mean(y ** 2)) + 1e-9
    y = y * db(mean_db) / rms
    p = np.abs(y).max()
    if p > db(-3): y *= db(-3) / p
    save(out, y)

# --- one-shots --------------------------------------------------------------------------------
shot("knock1", "knock1_a", 0.5)
knocks("knock3", "knock1_a", "knock1_b", 3)
knocks("knock4", "knock1_a", "knock1_b", 4)
shot("knock_player", "knock_player_a", 0.35)
shot("step_wood_1", "step_wood_a", 0.35, fout=0.06)
shot("step_wood_2", "step_wood_b", 0.35, fout=0.06)
shot("step_wood_3", "step_wood_c", 0.35, fout=0.06)
shot("step_wood_4", "step_wood_a", 0.35, pitch=0.93, fout=0.06)
shot("tap", "tap_a", 0.12, thr=-25)
shot("clunk", "clunk_a", 0.4)
shot("hiss", "hiss_a", 0.6)
shot("sting", "sting_a", 0.4)
shot("take", "take_a", 0.45)
shot("pour", "pour_a", 2.0, thr=-40, fout=0.2)
shot("pour_dark", "pour_dark_a", 2.0, thr=-40, fout=0.2)
shot("flame_catch", "flame_catch_a", 1.0, thr=-40, fout=0.15)
shot("clock_wind", "clock_wind_a", 1.5)
shot("clock_tick", "clock_tick_a", 0.15, thr=-25, fout=0.02)
shot("clock_six", "clock_six_a", 1.6, fout=0.2)
shot("bell_six", "bell_six_a", 3.0, fout=0.4)
shot("bell_dull", "bell_dull_a", 1.0, fout=0.15)
shot("bell_seven", "bell_seven_a", 4.1, thr=-50, fout=0.01)
shot("blanket", "blanket_a", 0.8, thr=-40, fout=0.1)
shot("scratch", "scratch_a", 1.5, thr=-40)
shot("whisper", "whisper_a", 1.0, thr=-40, fout=0.1)
shot("bolt", "bolt_a", 1.0)
shot("hatch_open", "hatch_open_a", 2.0, thr=-40, fout=0.15)
shot("door_slam", "door_slam_a", 1.3, fout=0.2)
shot("bar_drop", "bar_drop_a", 0.9)
shot("bar_lift", "bar_lift_a", 1.0)
shot("door_creak", "door_creak_a", 1.8, thr=-40, fout=0.15)
shot("door_rattle", "door_rattle_a", 1.0)
shot("breath", "breath_a", 1.8, thr=-45, fout=0.2)
shot("gust", "gust_a", 2.2, thr=-45, fout=0.3)
shot("bubble", "bubble_a", 0.3)
if os.path.exists(os.path.join(RAW, "page_a.mp3")):
    shot("page", "page_a", 0.5, thr=-40)

# --- music and ambience -----------------------------------------------------------------------
loop("mus_dusk", sys.argv[3] if len(sys.argv) > 3 else "mus_dusk_b")
loop("mus_lit", "mus_lit_a")
loop("mus_seat", "mus_seat_a", mean_db=-21.0)
loop("mus_dawn", "mus_dawn_b", mean_db=-20.0)
amb("amb_wind", "amb_wind_b")
amb("amb_cellar", "amb_cellar_b", mean_db=-30.0)
print("done")
