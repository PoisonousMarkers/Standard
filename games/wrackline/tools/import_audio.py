#!/usr/bin/env python3
"""WRACKLINE: turns the ElevenLabs recordings into the files in assets/audio/.

    python3 games/wrackline/tools/import_audio.py MASTERS_DIR [--only NAME ...]   make the files and sounds.json
    python3 games/wrackline/tools/import_audio.py MASTERS_DIR --choose            rank the takes, keep the best
    python3 games/wrackline/tools/import_audio.py --check                         measure what is in assets/audio/

audio_list.json, next to this script, is the list: what was asked of ElevenLabs for every sound, which takes
are kept (their generation ids), how loud each one should be and how far it carries, and which event of the
game plays it. MASTERS_DIR holds the takes as they were delivered: <name>/<generation id>.mp3.

What is done to a take (Python 3, numpy, ffmpeg and oggenc):
  * decoded at 48 kHz; mono, except the ambiences and the music;
  * a one-shot loses the silence before its first sound and after its last, and is faded at the end;
    where the game has a fixed time (a warning of 0.6 s) it is cut to `exact` seconds;
  * a loop has its end crossfaded into its start;
  * the radio goes through a narrow band and a little overload, the machines' log through a small loudspeaker;
  * a `middle` version is the near one with the air and the ground of so many `metres` between (`of`);
  * levelled to `db`: the loudest tenth of a second (0.4 s for speech), K-weighted as in ITU-R BS.1770.
    For the sounds that replaced a synthesised one it is that sound's level, so the game's mix still holds.
    The takes of one sound are then evened out, by that tenth and the loudest 0.4 s together, because a take
    that rings on is louder than one that doesn't. Peaks are rounded off under -1 dBFS, and lower where Ogg
    Vorbis would lift them over it;
  * written as Ogg Vorbis, <name>_<n>.ogg.

--choose can't listen. It drops takes that are broken for certain (silent, clipped, starting late, much too
short, or with a second sound after the first) and ranks the rest by how little is wrong with them.
"""
import argparse
import json
import math
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
LIST = os.path.join(HERE, "audio_list.json")
OUT = os.path.join(HERE, "..", "assets", "audio")
RATE = 48000
PEAK = 10 ** (-1.0 / 20)


# --- Reading, measuring ---------------------------------------------------------------------

def decode(path, channels=1):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le", "-ac", str(channels), "-ar", str(RATE), "-"],
                         check=True, stdout=subprocess.PIPE).stdout
    return np.frombuffer(raw, "<f4").reshape(-1, channels).astype(np.float64)


def spectrum_filter(x, response):
    """Filters along time with response(frequencies), a complex or real gain."""
    n = 1 << math.ceil(math.log2(len(x) + RATE // 10))
    gain = response(np.fft.rfftfreq(n, 1 / RATE))
    return np.fft.irfft(np.fft.rfft(x, n, axis=0) * gain[:, None], n, axis=0)[:len(x)]


def k_weight(x):
    def biquad(b, a, f):
        z = np.exp(-2j * np.pi * f / RATE)
        return (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)
    # The standard's own coefficients, for 48 kHz.
    return spectrum_filter(x, lambda f: biquad((1.53512485958697, -2.69169618940638, 1.19839281085285), (1, -1.69065929318241, 0.73248077421585), f)
                           * biquad((1, -2, 1), (1, -1.99004745483398, 0.99007225036621), f))


def loudness(x, window=0.1):
    """The loudest `window` seconds, in LUFS."""
    power = (k_weight(x) ** 2).sum(axis=1)
    n = int(window * RATE)
    if len(power) < n:
        power = np.pad(power, (0, n - len(power)))
    c = np.concatenate([[0.0], np.cumsum(power)])
    return -0.691 + 10 * math.log10(max((c[n:] - c[:-n]).max() / n, 1e-12))


def envelope(x, seconds=0.005):
    n = max(int(seconds * RATE), 1)
    power = (x ** 2).mean(axis=1)
    k = len(power) // n
    return np.sqrt(power[:k * n].reshape(k, n).mean(axis=1) + 1e-14)


# --- Shaping --------------------------------------------------------------------------------

def trim(x, head_db, tail_db=-52.0):
    env = envelope(x)
    top = env.max()
    first = np.flatnonzero(env > top * 10 ** (head_db / 20))[0]
    last = np.flatnonzero(env > top * 10 ** (tail_db / 20))[-1]
    n = int(0.005 * RATE)
    return x[max(first - 1, 0) * n:(last + 2) * n]


def fade(x, start, end):
    x = x.copy()
    a, b = min(int(start * RATE), len(x) // 4), min(int(end * RATE), len(x) // 2)
    if a:
        x[:a] *= (0.5 - 0.5 * np.cos(np.linspace(0, np.pi, a)))[:, None]
    if b:
        x[-b:] *= (0.5 + 0.5 * np.cos(np.linspace(0, np.pi, b)))[:, None]
    return x


def make_loop(x, seconds):
    n = min(int(seconds * RATE), len(x) // 4)
    t = np.linspace(0, np.pi / 2, n)[:, None]
    out = x[:len(x) - n].copy()
    out[:n] = x[:n] * np.sin(t) + x[-n:] * np.cos(t)
    return out


def band(x, low, high, order=4):
    f = lambda v: 1 / np.sqrt(1 + (low / np.maximum(v, 1e-3)) ** (2 * order)) / np.sqrt(1 + (v / high) ** (2 * order))
    return spectrum_filter(x, f)


def over_the_radio(x):
    x = band(x, 380, 3100)
    x = np.tanh(x / np.abs(x).max() * 2.2)
    hiss = np.random.default_rng(1).normal(size=x.shape)
    return band(x + band(hiss, 700, 3500) * 0.012, 330, 3400)


def small_loudspeaker(x):
    x = band(x, 240, 5200)
    x = np.tanh(x / np.abs(x).max() * 1.4)
    out = np.concatenate([x, np.zeros((int(0.25 * RATE), x.shape[1]))])
    for ms, gain in ((11, 0.28), (23, 0.2), (41, 0.13), (67, 0.08)):  # a bare metal room
        d = int(ms * RATE / 1000)
        out[d:d + len(x)] += x * gain
    return out


def far_off(x, metres):
    """What open ground does to a sound on its way: the air takes the top, the mud gives one dull echo
    back a moment later, and the hard front is worn down."""
    x = np.concatenate([x, np.zeros((int(0.35 * RATE), x.shape[1]))])
    high = 20000 / (1 + metres / 9)
    x = spectrum_filter(x, lambda f: 1 / np.sqrt(1 + (f / high) ** 4))
    rng = np.random.default_rng(int(metres))
    n = int(0.3 * RATE)
    smear = rng.normal(size=(n, 1)) * np.exp(-np.arange(n) / (0.055 * RATE))[:, None]
    smear = band(smear, 60, 0.5 * high, 2)[:, 0]
    smear *= 0.35 * min(metres / 60, 1.5) / np.sqrt((smear ** 2).sum())
    smear[0] += 1.0
    size = 1 << math.ceil(math.log2(len(x) + n))
    return np.fft.irfft(np.fft.rfft(x, size, axis=0) * np.fft.rfft(smear, size)[:, None], size, axis=0)[:len(x)]


def under(x, ceiling):
    """What goes over the ceiling is rounded off, not clipped."""
    knee = 0.6 * ceiling
    over = np.abs(x) > knee
    x = x.copy()
    x[over] = np.sign(x[over]) * (knee + (ceiling - knee) * np.tanh((np.abs(x[over]) - knee) / (ceiling - knee)))
    return x


def level(x, db, window):
    for _ in range(4):
        x = x * 10 ** ((db - loudness(x, window)) / 20)
        if np.abs(x).max() <= 0.6 * PEAK:
            break
        x = under(x, PEAK)
    return x


def even(takes, db):
    """The takes of one sound as loud as each other, and `db` between them."""
    if len(takes) < 2:
        return takes
    heard = lambda x: 0.5 * (loudness(x, 0.1) + loudness(x, 0.4))
    for _ in range(3):
        middle = np.mean([heard(x) for x in takes])
        takes = [under(x * 10 ** ((middle - heard(x)) / 20), PEAK) for x in takes]
        up = 10 ** ((db - np.mean([loudness(x, 0.1) for x in takes])) / 20)
        takes = [under(x * up, PEAK) for x in takes]
    return takes


def struck(x):
    """From where it really starts: the first sample half as loud as the loudest, and a millisecond before."""
    loud = np.abs(x).max(axis=1)
    return x[max(int(np.flatnonzero(loud > 0.5 * loud.max())[0]) - int(0.001 * RATE), 0):]


def held(n, hold, length):
    """1 for `hold` seconds, then down by 60 dB until `length`: nothing after a shot sounds like a second one."""
    t = np.arange(n) / RATE
    return np.where(t < hold, 1.0, 10 ** (-3 * np.clip((t - hold) / max(length - hold, 0.01), 0, 1.5)))[:, None]


def glide(x, start, end, seconds):
    """The recording with its pitch sliding from `start` to `end` times its own over `seconds`."""
    n = int(seconds * RATE)
    at = np.cumsum(start * (end / start) ** (np.arange(n) / n))
    at = at[at < len(x) - 1]
    return np.interp(at, np.arange(len(x)), x[:, 0])[:, None]


def pressed(x, db):
    """Driven into a soft limit: a loud thing's own dirt, and overtones a small loudspeaker can play."""
    x = np.tanh(10 ** (db / 20) * x / max(np.abs(x).max(), 1e-6))
    return x - x.mean(axis=0)


def master(masters, folder, take):
    """Where a take is. One of another folder says so itself: "folder/id"."""
    return os.path.join(masters, *(take.split("/") if "/" in take else (folder, take))) + ".mp3"


def pick_of(take, count, layer):
    """Which of its `count` recordings a layer plays in variant `take`: each in turn, and moved on by the layer's own
    number every time round, so that later variants are other combinations and not the first ones again."""
    return (take + take // count * layer) % count


def toned(x, bells):
    """The character of one gun: every bell is [Hz in its middle, dB, octaves to each side]."""
    def response(f):
        octave = np.log2(np.maximum(f, 1.0))
        return 10 ** (sum(db * np.exp(-0.5 * ((octave - math.log2(hz)) / wide) ** 2) for hz, db, wide in bells) / 20)
    return spectrum_filter(x, response)


def alike(takes, share):
    """Real recordings are far apart in colour. In a burst that sounds like several guns, so every take goes
    `share` of the way to the colour they have between them, octave by octave, by 8 dB at the most."""
    centres = [62 * 2 ** i for i in range(8)]

    def colour(x):
        power, f = np.abs(np.fft.rfft(x[:RATE // 4, 0], RATE)) ** 2, np.fft.rfftfreq(RATE, 1 / RATE)
        c = np.array([10 * np.log10(power[(f >= hz / 1.41) & (f < hz * 1.41)].sum() + 1e-9) for hz in centres])
        return c - 10 * np.log10((10 ** (c / 10)).sum())
    own = [colour(x) for x in takes]
    middle = np.mean(own, axis=0)
    return [toned(x, [[hz, g, 0.5] for hz, g in zip(centres, np.clip(share * (middle - c), -8, 8))]) for x, c in zip(takes, own)]


def built(entry, masters, take):
    """A sound put together from layers, each with one job: the crack, the body, the thump, the mechanism.
    The variants are other recordings together, and differ by a little in pitch, balance and time."""
    rng = np.random.default_rng([take, *entry["name"].encode()])
    n = int(entry["longest"] * RATE)
    out = np.zeros((n, 1))
    for number, layer in enumerate(entry["layers"]):
        length = layer.get("length", entry["longest"])
        ids = layer["takes"]
        x = decode(master(masters, layer["from"], ids[pick_of(take, len(ids), number)]))
        x = struck(x) if layer.get("struck", True) else trim(x, layer.get("head", -36.0))
        first, last = layer.get("glide", [layer.get("pitch", 1.0)] * 2)
        off = 1 + 0.018 * rng.uniform(-1, 1)
        x = glide(x, first * off, last * off, length)
        if "drive" in layer:
            x = pressed(x, layer["drive"])
        if "low" in layer or "high" in layer:
            x = band(x, layer.get("low", 20), layer.get("high", 20000), 2)
        x = x[:n] * held(min(len(x), n), layer.get("hold", 0.03), length)
        if "rise" in layer:
            x = x * np.clip(np.arange(len(x)) / RATE / layer["rise"], 0, 1)[:, None] ** 1.5
        x = x / max(np.abs(x).max(), 1e-6) * 10 ** ((layer["db"] + 0.8 * rng.uniform(-1, 1)) / 20)
        start = int(RATE * layer.get("at", 0.0) * (1 + 0.1 * rng.uniform(-1, 1)))
        x = x[:n - start]
        out[start:start + len(x)] += x
    if "tone" in entry:
        out = toned(out, entry["tone"])
    out = pressed(out, entry.get("drive", 6.0))
    out = band(out, 32, 20000, 2)  # what no loudspeaker plays only takes room from the rest
    return level(fade(out, 0.0003, 0.2 * n / RATE), entry["db"], 0.1)


def shape(entry, path, near=None):
    kind = entry["kind"]
    if near:  # the middle version of another sound
        x = far_off(path if isinstance(path, np.ndarray) else shape(near, path), entry["metres"])
        x = trim(x, -40.0, -46.0)
        return level(fade(x[:int(near.get("longest", 9.0) * RATE * 1.4)], 0.001, min(0.3 * len(x) / RATE, 0.2)), entry["db"], 0.1)
    x = decode(path, 2 if entry.get("stereo") else 1)
    if "cut" in entry:  # a sentence that is no longer true, from pause to pause
        a, b = (int(t * RATE) for t in entry["cut"])
        x = np.concatenate([fade(x[:a], 0.001, 0.01), fade(x[b:], 0.01, 0.001)])
    if "drive" in entry:
        x = pressed(x, entry["drive"])
    if kind == "loop":
        if "top" in entry:
            x = band(x, 25, entry["top"], 1)
        x = make_loop(x, entry.get("crossfade", 0.5))
        return level(x, entry["db"], 0.4)
    if kind == "music":
        return level(fade(trim(x, entry.get("head", -50.0)), 0.02, entry.get("fade", 1.5)), entry["db"], 0.4)
    if kind == "voice":
        x = fade(trim(x, -38.0, -45.0), 0.01, 0.05)
        x = {"radio": over_the_radio, "log": small_loudspeaker}.get(entry["who"], lambda v: band(v, 90, 16000, 2))(x)
        return level(fade(x, 0.005, 0.03), entry["db"], 0.4)
    x = trim(x, entry.get("head", -32.0))
    if "after" in entry:  # only what comes back from the land, without the shot itself
        cut = x[int(entry["after"] * RATE):]
        x = cut * np.clip(np.arange(len(cut)) / RATE / 0.04, 0, 1)[:, None]
    if "top" in entry:  # far away: nothing much above so many Hz
        x = band(x, 25, entry["top"], 1)
    longest = entry.get("exact") or entry.get("longest")
    if longest:
        x = x[:int(longest * RATE)]
        if entry.get("exact") and len(x) < int(longest * RATE):
            x = np.concatenate([x, np.zeros((int(longest * RATE) - len(x), x.shape[1]))])
    return level(fade(x, 0.001, entry.get("fade", min(0.25 * len(x) / RATE, 0.12))), entry["db"], 0.1)


def write(x, path):
    """Ogg Vorbis can lift a peak a little: then once more, from a lower ceiling."""
    ceiling = PEAK
    while True:
        encode(x, path)
        over = np.abs(decode(path, x.shape[1])).max()
        if over <= 0.95 or ceiling < 0.5:
            return
        ceiling *= 0.93 / over
        x = under(x, ceiling)


def encode(x, path):
    raw = (np.clip(x, -1, 1) * 32767).round().astype("<i2").tobytes()
    subprocess.run(["oggenc", "-Q", "-r", "-B", "16", "-C", str(x.shape[1]), "-R", str(RATE), "-q", "5", "-s", "1", "-o", path, "-"],
                   input=raw, check=True)


# --- Choosing -------------------------------------------------------------------------------

def faults(entry, path):
    """(points against a take, why). 100 or more: not to be used."""
    x = decode(path)
    env = envelope(x)
    top = env.max()
    if top < 1e-3:
        return 100.0, ["silent"]
    points, why = 0.0, []

    def against(p, text):
        nonlocal points
        if p > 0:
            points += p
            why.append(text)
    flat = np.mean(np.abs(x) > 0.985)
    against(min(flat * 4000, 40), f"clipped {100 * flat:.2f}%")
    if entry["kind"] == "loop":
        seconds = envelope(x, 0.5)
        swing = 20 * np.log10(seconds.max() / max(seconds.min(), 1e-6))
        against(max(swing - 12, 0) * 2, f"uneven {swing:.0f} dB")
        jump = abs(20 * np.log10(seconds[0] / max(seconds[-1], 1e-9)))
        against(max(jump - 4, 0) * 3, f"ends {jump:.0f} dB apart")
        return points, why
    if entry["kind"] in ("voice", "music"):
        return points, why
    db = 20 * np.log10(env / top)
    onset = np.flatnonzero(db > -32)[0] * 0.005
    against(max(onset - 0.12, 0) * 60, f"starts at {onset:.2f} s")
    if entry.get("single"):  # one bang, one click: nothing after it
        after = db[int((np.argmax(env) * 0.005 + entry["single"]) / 0.005):]
        # a second attack: 10 ms that jump up 9 dB from the 30 ms before, and are loud
        for i in range(8, len(after)):
            if after[i] > -16 and after[i] - after[i - 8:i - 2].max() > 9:
                against(35, "a second sound after it")
                break
    length = np.flatnonzero(db > -45)[-1] * 0.005 - onset
    if entry.get("exact"):
        against(max(entry["exact"] * 0.6 - length, 0) * 80, f"only {length:.2f} s")
    quiet = 20 * np.log10(np.median(env) / top)
    if entry.get("single"):
        against(max(quiet + 22, 0) * 1.0, "noise under it")
    return points, why


def choose(items, masters):
    for name, e in items.items():
        if "layers" in e or "of" in e:
            continue
        folder = os.path.join(masters, e.get("folder", name))
        takes = sorted(f[:-4] for f in os.listdir(folder) if f.endswith(".mp3")) if os.path.isdir(folder) else []
        if not takes:
            continue
        ranked = sorted((faults(e, os.path.join(folder, t + ".mp3")) + (t,) for t in takes), key=lambda r: r[0])
        kept = [r for r in ranked if r[0] < 30][:e["keep"]] or ranked[:1]
        e["takes"] = [r[2] for r in kept]
        notes = [f"{r[2]}: {', '.join(r[1])} ({r[0]:.0f})" for r in ranked if r[0] >= 10]
        print(f"{name}: kept {len(kept)} of {len(takes)}" + ("; " + "; ".join(notes) if notes else ""))


# --- The catalogue the game reads -------------------------------------------------------------

def taken(items, e):
    e = items[e["of"]] if "of" in e else e
    return list(range(e["variants"])) if "layers" in e else e.get("takes", [])


def catalogue(data):
    sounds = {}
    for name, e in data["sounds"].items():
        files = [f"{name}_{i + 1}.ogg" for i in range(len(taken(data["sounds"], e)))]
        files = [f for f in files if os.path.exists(os.path.join(OUT, f))]
        if not files:
            continue
        s = {"files": files}
        for key in ("volume", "nearest", "farthest", "middle", "far", "reach"):
            if key in e:
                s[key] = e[key]
        if e["kind"] in ("loop",):
            s["loop"] = True
        if e["kind"] == "voice":
            s["text"] = e["said"]
        sounds[name] = s
    pick = lambda table: {k: v for k, v in table.items() if v in sounds}
    return {"sounds": sounds, "events": pick(data["events"]), "marks": pick(data["marks"])}


def dump(data, path, wide=()):
    """One line per sound: a list people can read, and git can compare."""
    with open(path, "w", encoding="utf-8") as f:
        f.write("{\n")
        parts = []
        for key, table in data.items():
            rows = ",\n".join(f"    {json.dumps(k, ensure_ascii=False)}: {json.dumps(v, ensure_ascii=False)}" for k, v in table.items())
            parts.append(f'  "{key}": {{\n{rows}\n  }}')
        f.write(",\n".join(parts) + "\n}\n")


def check():
    bad = 0
    total = 0
    for f in sorted(os.listdir(OUT)):
        if not f.endswith(".ogg"):
            continue
        path = os.path.join(OUT, f)
        total += os.path.getsize(path)
        channels = int(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=channels", "-of", "csv=p=0", path], check=True,
                                      stdout=subprocess.PIPE, text=True).stdout.strip().split()[0])
        x = decode(path, channels)
        peak = np.abs(x).max()
        ends = max(np.abs(x[:3]).max(), np.abs(x[-3:]).max())
        seam = np.abs(x[0] - x[-1]).max()
        note = "" if peak <= 1.0 else "  OVER"
        bad += bool(note)
        print(f"{f:32} {channels} ch {len(x) / RATE:7.2f} s  peak {20 * math.log10(max(peak, 1e-6)):6.1f} dB  loudest {loudness(x):6.1f} LUFS  ends {ends:.3f}  seam {seam:.3f}{note}")
    print(f"{total / 1e6:.1f} MB")
    return bad


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("masters", nargs="?")
    p.add_argument("--only", nargs="*")
    p.add_argument("--choose", action="store_true")
    p.add_argument("--check", action="store_true")
    a = p.parse_args()
    if a.check:
        sys.exit(1 if check() else 0)
    if not a.masters:
        p.error("MASTERS_DIR is needed")
    with open(LIST, encoding="utf-8") as f:
        data = json.load(f)
    items = {k: v for k, v in data["sounds"].items() if not a.only or k in a.only}
    if a.choose:
        choose(items, a.masters)
        dump(data, LIST)
        return
    os.makedirs(OUT, exist_ok=True)

    def one(job):
        name, e = job
        near = data["sounds"][e["of"]] if "of" in e else None
        source = near or e
        if "layers" in source:
            paths = [built(dict(source, name=e.get("of", name)), a.masters, t) for t in taken(data["sounds"], e)]
        else:
            paths = [master(a.masters, source.get("folder", e.get("of", name)), t) for t in taken(data["sounds"], e)]
        missing = [p for p in paths if isinstance(p, str) and not os.path.exists(p)]
        if missing:
            return 0, missing
        takes = [p if "layers" in e else shape(e, p, near) for p in paths]
        if "alike" in e:
            takes = [level(x, e["db"], 0.1) for x in alike(takes, e["alike"])]
        if e["kind"] == "shot" and not e.get("uneven"):
            takes = even(takes, e["db"])
        for i, x in enumerate(takes):
            write(x, os.path.join(OUT, f"{name}_{i + 1}.ogg"))
        return len(takes), []
    with ThreadPoolExecutor(max_workers=4) as pool:
        done = list(pool.map(one, items.items()))
    missing = [m for _, ms in done for m in ms]
    for m in missing:
        print(m, "is missing")
    dump(catalogue(data), os.path.join(OUT, "sounds.json"))
    print(f"{sum(n for n, _ in done)} files")


if __name__ == "__main__":
    main()
