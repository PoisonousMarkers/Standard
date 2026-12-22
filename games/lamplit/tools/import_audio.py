#!/usr/bin/env python3
"""LAMPLIT: turns the game's ElevenLabs recordings into the files in assets/sounds/.

    python3 games/lamplit/tools/import_audio.py MASTERS_DIR [outdir] [--check]

Every sound, the ambience and the music were generated with ElevenLabs (Sound Effects v3
and Music v2.5) from the prompts in ASSETS below; ASSETS also names the take that was
kept (its generation id) and what is done to it here. MASTERS_DIR holds those takes as
ElevenLabs delivers them (MP3), one per asset: <name>.mp3 (ui_hover.mp3, music_night.mp3).

What this does to each take (Python 3, numpy and ffmpeg):
  * decodes it, at 44.1 kHz (48 kHz for the music, its own rate);
  * shifts its pitch where the game needs a particular register (`semitones`): the buy
    chimes are pitched up a scale by lamp tier in the game (up to +16 semitones), so the
    takes are brought down to E5 first, as the old synthesised chime was;
  * trims the silence before the first transient and the tail below -60 dB, then fades
    both ends (a raised cosine) so nothing clicks;
  * folds to mono unless the asset keeps its stereo (`stereo`): the lamp "whoomp" is
    played in 3D and the short UI and game sounds gain nothing from width;
  * sets the loudness to what the old synthesised sound had (`lufs`, ITU-R BS.1770 style:
    K-weighting, 400 ms blocks, gating), so the game's mix and volumes still hold, with
    the peak kept under -1 dBFS;
  * loops: the ambience was generated as a seamless loop; the music was not, so its loop
    point is found here (the moment near the end whose next two seconds sound most like
    the first two) and the end is crossfaded into the start;
  * writes short sounds as 16-bit WAV, and the two long loops as Ogg Vorbis (q6), which
    the engine reads too, to keep them in stereo at full rate without 30 MB WAV files.

--check reads the files back and prints rate, channels, length, size, peak, loudness, the
ends of every one-shot (they must start and end at silence) and how each loop's end
meets its start.
"""
import math
import os
import subprocess
import sys
import tempfile
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_OUT = os.path.join(HERE, "..", "assets", "sounds")
MAX_PEAK_DB = -1.0

SFX_MODEL = "eleven_text_to_sound_v3"
MUSIC_MODEL = "eleven_music_v2_5"

# name -> the take kept and what is done to it.
#   prompt, params    what was asked of ElevenLabs
#   generation        the generation id of the take kept (of four)
#   lufs              target loudness (the old synthesised sound's)
#   semitones         pitch shift (resampling: the sound gets longer as it gets lower)
#   start / length    seconds kept, after the shift (start=None: from the first transient)
#   stereo            keep the take's stereo
#   loop              "native" (generated as a loop) or "crossfade" (find a loop point)
ASSETS = {
    "ui_hover": dict(
        prompt="UI hover sound: one tiny soft glassy tick, a fingernail lightly tapping a crystal glass, "
               "starts instantly, very short, clean, close-mic",
        params={}, generation="QBG6yYzNRQxbdcjSmlq0", lufs=-24.6, length=0.35),
    "ui_click": dict(
        prompt="Small warm wooden button click, short crisp knock on hardwood with a soft brass latch, close-mic, dry",
        params={"duration_seconds": 0.5, "prompt_influence": 0.6}, generation="9uNQI8QLSQEhWbWSLZ3m",
        lufs=-27.8, length=0.3),
    "tab": dict(
        prompt="Quick page turn of a thick paper ledger, short soft paper swish ending in a tiny tick, close-mic, dry",
        params={"duration_seconds": 0.6, "prompt_influence": 0.6}, generation="wTrEaio96wMZKWlcsTIG",
        lufs=-27.9, length=0.45),
    "buy": dict(
        prompt="Single clear glass chime note, one pure bell-like ping struck once with a soft mallet, "
               "gentle shimmering decay, warm, small room",
        params={"duration_seconds": 1.6, "prompt_influence": 0.6}, generation="GTb58GYrnCcbKxAamnEW",
        lufs=-16.3, semitones=-6.7, length=2.0),  # its fundamental, 972 Hz, to E5 (659 Hz)
    "buy_big": dict(
        prompt="Quick rising arpeggio of glass chimes, five bright bell notes climbing fast, then a warm shimmer "
               "of tiny glass sparkles, magical but soft",
        params={"duration_seconds": 2.6, "prompt_influence": 0.5}, generation="OZ9fkWZQFgZ91YNP3Mab",
        lufs=-18.1, semitones=-6.7, length=3.0, stereo=True),  # with the buy chime: it is tier-pitched too
    "upgrade": dict(
        prompt="Two warm wooden marimba notes rising a fifth, followed by a soft glittering sparkle of small bells, "
               "satisfying power-up, gentle",
        params={"duration_seconds": 1.8, "prompt_influence": 0.5}, generation="uzQnEOXObFRyk8vEy2IO",
        lufs=-16.7, length=1.6),
    "milestone": dict(
        prompt="One warm tuned brass handbell struck once, rich round tone with a long shimmering ring-out, "
               "achievement, distant harbour air",
        params={"duration_seconds": 4, "prompt_influence": 0.5}, generation="vYR3Tm9jklgnnwOxOQOQ",
        lufs=-20.6, semitones=-3.0, length=4.5, stereo=True),
    "strike_1": dict(
        prompt="Wooden match struck on a matchbox, sharp scratch then a bright pop and the flare whooshing alight, "
               "brief crackle, close-mic",
        params={"duration_seconds": 1.5, "prompt_influence": 0.6}, generation="PommqZvPBD6fenjcHEal",
        lufs=-23.3, length=1.45),
    "strike_2": dict(prompt="(as strike_1, another take)", params={"duration_seconds": 1.5, "prompt_influence": 0.6},
                     generation="bxhqxxPfSqEmXp5JPNcs", lufs=-24.0, length=1.45),
    "strike_3": dict(prompt="(as strike_1, another take)", params={"duration_seconds": 1.5, "prompt_influence": 0.6},
                     generation="SoquWnoxs56op71Q2f9g", lufs=-23.3, length=1.45),
    "cant_afford": dict(
        prompt="Short muted dull thunk, soft knock on a padded wooden box, low pitch, dry, gentle denial sound",
        params={"duration_seconds": 0.6, "prompt_influence": 0.6}, generation="rBrPChrv2nstYAv21JBY",
        lufs=-25.9, length=0.45),
    "dawn": dict(
        prompt="Slow rising orchestral swell of warm strings and soft choir pad building into a bright major chord, "
               "distant church bells ringing at the peak, then a long glowing fade",
        params={"duration_seconds": 8.5, "prompt_influence": 0.5}, generation="GwWkDyiuxFJHLP1OrnfQ",
        lufs=-23.0, start=0.0, length=8.4, stereo=True),
    "welcome": dict(
        prompt="Gentle three-note music box chime rising, soft and welcoming, warm celesta tone with a little reverb",
        params={"duration_seconds": 3.5, "prompt_influence": 0.5}, generation="afZtrVoQpSK4JpsJ9YZP",
        lufs=-19.4, length=3.45, stereo=True),
    "lamp_on": dict(
        prompt="Gas burner igniting: a soft round low-frequency whoomp as the flame catches, "
               "short warm fwoosh that fades out quickly",
        params={}, generation="P1gRvIDoWiJbbmnj42SS", lufs=-25.3, length=1.2),
    "harbour_ambience": dict(
        prompt="Quiet harbour at night, gentle water lapping against a stone quay and wooden boat hulls, soft distant "
               "wind, occasional creak of mooring ropes, a faraway bell buoy, calm",
        params={"duration_seconds": 30, "loop": True, "prompt_influence": 0.4}, generation="hZZCjSuElkUQNQUTlsAE",
        lufs=-16.0, stereo=True, loop="native"),
    "music_night": dict(
        model=MUSIC_MODEL,
        prompt="Calm, cozy ambient instrumental for a relaxing idle game at night. Slow tempo around 70 BPM in D major. "
               "Warm felt piano playing sparse gentle melodies over soft sustained string pads, a muted acoustic guitar "
               "picking quiet arpeggios, light celesta and glass-like chimes now and then, and a soft low cello drone. "
               "No drums, no vocals. Intimate, warm, slightly nostalgic and hopeful, lo-fi warmth with a soft room "
               "reverb. The energy stays low and even the whole way through, with no big build or ending, so it can "
               "loop: it starts and ends on the same quiet pad chord.",
        params={"duration_seconds": 150, "instrumental": True}, generation="6y1aIrJj3UuqL5ErfRbZ",
        lufs=-16.0, stereo=True, loop="crossfade", rate=48000),
}
LOOP_FILES = {"harbour_ambience", "music_night"}


def out_name(name):
    return name + (".ogg" if name in LOOP_FILES else ".wav")


# ------------------------------------------------------------------------------ basics

def db(x):
    return 20.0 * math.log10(max(x, 1e-12))


def undb(d):
    return 10.0 ** (d / 20.0)


def decode(path, rate, semitones=0.0):
    """Any file ffmpeg reads -> float32 (frames, 2) at `rate`, pitch-shifted by resampling."""
    af = []
    if semitones:
        ratio = 2.0 ** (semitones / 12.0)
        # Reinterpret the samples at a lower (higher) rate, then resample back to `rate`.
        af.append(f"aresample={rate},asetrate={rate * ratio:.6f}")
    af.append(f"aresample={rate}:filter_size=64:cutoff=0.97")
    cmd = ["ffmpeg", "-v", "error", "-i", path, "-af", ",".join(af), "-ac", "2", "-f", "f32le", "-"]
    raw = subprocess.run(cmd, check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype="<f4").reshape(-1, 2).astype(np.float64)


def raised_cosine(n):
    return 0.5 - 0.5 * np.cos(np.linspace(0, math.pi, n))


def fade_ends(x, sr, attack=0.003, release=0.05):
    x = x.copy()
    a, r = max(1, int(attack * sr)), max(1, int(release * sr))
    x[:a] *= raised_cosine(a)[:, None]
    x[-r:] *= raised_cosine(r)[::-1][:, None]
    return x


def envelope_db(x, sr, ms=5):
    """Peak level per `ms` block (both channels), in dB relative to the whole peak."""
    m = np.max(np.abs(x), axis=1)
    hop = max(1, int(sr * ms / 1000))
    blocks = m[: len(m) // hop * hop].reshape(-1, hop).max(axis=1)
    return np.array([db(b) for b in blocks]) - db(m.max()), hop


def first_transient(x, sr, rel_db=-30.0, preroll=0.004):
    env, hop = envelope_db(x, sr)
    i = int(np.argmax(env > rel_db))
    return max(0, i * hop - int(preroll * sr))


# ------------------------------------------------------------------------------ loudness

def _biquad_response(b, a, w):
    z = np.exp(-1j * w)
    return (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)


def k_weight(x, sr):
    """BS.1770 K-weighting (the shelf and high-pass, evaluated at each bin's frequency),
    applied as a zero-phase magnitude in the frequency domain."""
    n = len(x)
    m = 1 << int(math.ceil(math.log2(n + sr)))
    f = np.fft.rfftfreq(m, 1.0 / sr)
    w = 2 * math.pi * f / 48000.0
    shelf = _biquad_response([1.53512485958697, -2.69169618940638, 1.19839281085285],
                             [1.0, -1.69065929318241, 0.73248077421585], w)
    hp = _biquad_response([1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621], w)
    return np.fft.irfft(np.fft.rfft(x, m) * np.abs(shelf * hp), m)[:n]


def lufs(x, sr, loop=False):
    """Integrated loudness of mono or (frames, channels): 400 ms blocks, 75 % overlap,
    -70 LUFS absolute gate, -10 LU relative gate; channels are summed by power. A loop is
    measured as it plays (wrapped)."""
    if x.ndim == 1:
        x = x[:, None]
    if loop:
        x = np.concatenate([x, x[: int(0.4 * sr)]])
    ys = [k_weight(x[:, c], sr) for c in range(x.shape[1])]
    blk, hop = int(0.4 * sr), int(0.1 * sr)
    n = len(ys[0])
    starts = [0] if n < blk else range(0, n - blk + 1, hop)
    ms = np.array([sum(np.mean(y[i:i + blk] ** 2) for y in ys) for i in starts])
    ld = -0.691 + 10 * np.log10(np.maximum(ms, 1e-20))
    ms = ms[ld > -70]
    if len(ms) == 0:
        return -99.0
    rel = -0.691 + 10 * math.log10(np.mean(ms)) - 10
    ld = -0.691 + 10 * np.log10(np.maximum(ms, 1e-20))
    ms = ms[ld > rel]
    return -0.691 + 10 * math.log10(np.mean(ms))


def soft_ceiling(x, ceiling):
    """Leaves everything under 70 % of the ceiling alone and rounds peaks off smoothly."""
    t = 0.7 * ceiling
    a = np.abs(x)
    over = a > t
    y = x.copy()
    y[over] = np.sign(x[over]) * (t + (ceiling - t) * np.tanh((a[over] - t) / (ceiling - t)))
    return y


def loudness_normalize(x, sr, target, loop=False):
    x = x * undb(target - lufs(x, sr, loop))
    ceiling = undb(MAX_PEAK_DB)
    if np.max(np.abs(x)) > ceiling:
        x = soft_ceiling(x, ceiling)
        x = x * undb(target - lufs(x, sr, loop))
        if np.max(np.abs(x)) > ceiling:  # a transient-heavy sound: the ceiling wins
            x = x * (ceiling / np.max(np.abs(x)))
    return x


# ------------------------------------------------------------------------------ loops

def spectral_frames(m, sr, hop_s=0.05, n=4096):
    """Log-magnitude spectra (60 Hz..8 kHz) of a mono signal every hop_s seconds."""
    hop = int(hop_s * sr)
    win = np.hanning(n)
    f = np.fft.rfftfreq(n, 1.0 / sr)
    band = (f > 60) & (f < 8000)
    frames = np.array([np.abs(np.fft.rfft(m[i:i + n] * win))[band] for i in range(0, len(m) - n, hop)])
    return np.log(frames + 1e-6), hop


def crossfade_loop(x, sr, fade_s=2.5, search_s=45.0):
    """Finds the loop length N (in the last `search_s` seconds) where the `fade_s` seconds
    from N sound most like the first `fade_s` seconds, and crossfades them: the result is
    x[:N] whose start is x[N:N+fade] fading into x[:fade]. Playing it in a loop, the end
    (x[N-1]) runs straight into x[N] (the start of the fade), so there is no seam."""
    m = x.mean(axis=1)
    S, hop = spectral_frames(m, sr)
    k = int(fade_s * sr / hop)
    head = S[:k]
    head = head - head.mean()
    best, best_n = None, None
    lo = max(k, (len(m) - int(search_s * sr)) // hop)
    hi = (len(m) - int(fade_s * sr)) // hop - k - 1
    for i in range(lo, hi):
        seg = S[i:i + k]
        seg = seg - seg.mean()
        d = float(np.mean((seg - head) ** 2))
        if best is None or d < best:
            best, best_n = d, i
    # Refine to the sample: the offset (within one frame) where the waveforms line up best.
    coarse = best_n * hop
    w = int(0.25 * sr)
    ref = m[:w]
    lags = range(max(0, coarse - hop), min(len(m) - int(fade_s * sr) - w, coarse + hop))
    n = max(lags, key=lambda i: float(np.dot(m[i:i + w], ref)))
    f = int(fade_s * sr)
    t = np.linspace(0, math.pi / 2, f)[:, None]
    out = x[:n].copy()
    out[:f] = x[:f] * np.sin(t) + x[n:n + f] * np.cos(t)  # equal power: the two are different moments
    return out, n / sr, best


def seam_report(x, sr, frame_s=0.05):
    """How the end joins the start. The loop is played twice in a row and cut in 50 ms
    frames; at every frame boundary we measure the change of spectrum (flux) and of level
    from one frame to the next. The seam is good if its changes are no bigger than the
    biggest changes everywhere else in the loop (a note starting, a wave on the quay): a
    loop point may fall on a note's attack, which is a big change, but never a bigger one
    than the music makes by itself. Also the sample step across the seam against the 99th
    percentile of all steps."""
    m = x.mean(axis=1) if x.ndim == 2 else x
    steps = np.abs(np.diff(m))
    jump = abs(m[0] - m[-1])
    two = np.concatenate([m, m])
    n = int(frame_s * sr)
    win = np.hanning(n)
    count = len(two) // n
    seam = len(m) // n  # the frame that starts at (or just after) the seam
    shift = len(m) - seam * n  # line the frames up so one boundary is exactly the seam
    two = np.concatenate([two[shift:], two[:shift]])
    frames = two[: count * n].reshape(count, n)
    spec = np.log(np.abs(np.fft.rfft(frames * win, axis=1)) + 1e-5)
    level = np.array([db(math.sqrt(np.mean(f * f))) for f in frames])
    flux = np.sqrt(np.mean(np.diff(spec, axis=0) ** 2, axis=1))
    dlev = np.abs(np.diff(level))
    i = seam - 1  # the change from the last frame of the loop to the first
    others = np.ones(len(flux), bool)
    others[i] = False
    others[(i + seam) % len(flux)] = False  # the same seam, the second time round
    return {
        "jump": jump, "p99": float(np.percentile(steps, 99)),
        "flux": float(flux[i]), "flux_max": float(flux[others].max()),
        "lvl": float(dlev[i]), "lvl_max": float(dlev[others].max()),
    }


# ------------------------------------------------------------------------------ output

def write_wav(path, x, sr, rng):
    """16-bit PCM with TPDF dither; x is (frames, channels)."""
    d = (rng.random(x.shape) - rng.random(x.shape)) / 32768.0
    y = np.clip(np.round((x + d) * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(x.shape[1])
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(y.tobytes())


def write_ogg(path, x, sr, rng, quality=6):
    """Ogg Vorbis. Lossy coding can push a sharp transient's peak up by a dB or two: the
    file is read back and, if a peak went over MAX_PEAK_DB, encoded again a little lower."""
    for _ in range(4):
        with tempfile.TemporaryDirectory() as tmp:
            wav = os.path.join(tmp, "in.wav")
            write_wav(wav, x, sr, rng)
            # -map_metadata -1 / bitexact: no encoder tags or version in the file.
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", wav, "-map_metadata", "-1", "-fflags", "+bitexact",
                            "-c:a", "libvorbis", "-q:a", str(quality), path], check=True)
        peak = db(np.max(np.abs(read_any(path)[0])))
        if peak <= MAX_PEAK_DB:
            return
        x = x * undb(MAX_PEAK_DB - peak - 0.2)


def read_any(path):
    """WAV or Ogg -> (float (frames, channels), rate, channels)."""
    probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
                            "stream=sample_rate,channels", "-of", "csv=p=0", path],
                           check=True, capture_output=True, text=True).stdout.strip().split(",")
    sr, ch = int(probe[0]), int(probe[1])
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le", "-"], check=True,
                         capture_output=True).stdout
    return np.frombuffer(raw, dtype="<f4").reshape(-1, ch).astype(np.float64), sr, ch


# ------------------------------------------------------------------------------ main

def make(name, spec, masters, out, rng):
    sr = spec.get("rate", 44100)
    x = decode(os.path.join(masters, name + ".mp3"), sr, spec.get("semitones", 0.0))
    loop = spec.get("loop")
    note = ""
    if loop == "crossfade":
        x, secs, score = crossfade_loop(x, sr)
        note = f"loop point {secs:.2f} s (spectral distance {score:.3f})"
    elif loop is None:
        start = spec.get("start")
        i = first_transient(x, sr) if start is None else int(start * sr)
        x = x[i:]
        if "length" in spec:
            x = x[: int(spec["length"] * sr)]
        # Drop the tail once it is under -60 dB for good, then fade what is left.
        env, hop = envelope_db(x, sr)
        loud = np.nonzero(env > -60.0)[0]
        if len(loud):
            x = x[: min(len(x), (loud[-1] + 1) * hop + int(0.02 * sr))]
        x = fade_ends(x, sr, release=min(0.25, 0.25 * len(x) / sr))
    if not spec.get("stereo"):
        x = x.mean(axis=1, keepdims=True)
    x = loudness_normalize(x, sr, spec["lufs"], loop=loop is not None)
    path = os.path.join(out, out_name(name))
    if name in LOOP_FILES:
        write_ogg(path, x, sr, rng)
    else:
        write_wav(path, x, sr, rng)
    print(f"{out_name(name):24} {len(x) / sr:6.2f} s  {note}")


def check(out):
    ok = True
    total = 0
    print(f"{'file':24} {'rate':>6} {'ch':>2} {'secs':>6} {'KB':>6} {'peak dBFS':>9} {'LUFS':>6}  notes")
    for name in ASSETS:
        path = os.path.join(out, out_name(name))
        x, sr, ch = read_any(path)
        size = os.path.getsize(path)
        total += size
        pk = db(np.max(np.abs(x)))
        note = ""
        if pk > MAX_PEAK_DB + 0.3:
            note += f" PEAK OVER {MAX_PEAK_DB} dB"
            ok = False
        loop = name in LOOP_FILES
        if loop:
            r = seam_report(x, sr)
            note += (f"seam: step {r['jump']:.4f} (99% of steps < {r['p99']:.4f}); spectral change {r['flux']:.2f} "
                     f"(biggest elsewhere {r['flux_max']:.2f}); level change {r['lvl']:.1f} dB "
                     f"(biggest elsewhere {r['lvl_max']:.1f})")
            if r["jump"] > r["p99"] or r["flux"] > r["flux_max"] or r["lvl"] > r["lvl_max"]:
                note += " BAD SEAM"
                ok = False
        else:
            head, tail = np.max(np.abs(x[0])), np.max(np.abs(x[-int(0.002 * sr):]))
            note += f"starts {head:.4f}, ends {tail:.5f}"
            if head > 0.01 or tail > 0.002:
                note += " CLICK?"
                ok = False
        print(f"{out_name(name):24} {sr:6d} {ch:2d} {len(x) / sr:6.2f} {size / 1024:6.0f} {pk:9.2f} "
              f"{lufs(x, sr, loop):6.1f}  {note}")
    print(f"total {total / 1024 / 1024:.2f} MB")
    return ok


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if "--check" in sys.argv and len(args) <= 1:
        out = os.path.abspath(args[0] if args else DEFAULT_OUT)
        sys.exit(0 if check(out) else 1)
    if not args:
        print(__doc__)
        sys.exit(2)
    masters = os.path.abspath(args[0])
    out = os.path.abspath(args[1] if len(args) > 1 else DEFAULT_OUT)
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(1234)
    for name, spec in ASSETS.items():
        make(name, spec, masters, out, rng)
    if "--check" in sys.argv:
        sys.exit(0 if check(out) else 1)


if __name__ == "__main__":
    main()
