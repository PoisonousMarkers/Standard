#!/usr/bin/env python3
"""split.py IN.mp3 NODE NLINES OUTDIR -> OUTDIR/NODE_1.wav .. NODE_n.wav
Splits a node's take at its n-1 longest interior silences, trims, normalizes, 44.1k mono s16."""
import re, subprocess, sys, os

def silences(path, db=-40, d=0.2):
    out = subprocess.run(["ffmpeg", "-nostdin", "-hide_banner", "-i", path, "-af",
                          f"silencedetect=noise={db}dB:d={d}", "-f", "null", "-"],
                         capture_output=True, text=True).stderr
    starts = [float(x) for x in re.findall(r"silence_start: ([\d.]+)", out)]
    ends = [float(x) for x in re.findall(r"silence_end: ([\d.]+)", out)]
    dur = float(re.search(r"Duration: (\d+):(\d+):([\d.]+)", out).groups()[2]) + \
        60 * float(re.search(r"Duration: (\d+):(\d+):([\d.]+)", out).groups()[1])
    if len(ends) < len(starts):
        ends.append(dur)
    return list(zip(starts, ends)), dur

def main():
    src, node, n, outdir = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
    sil, dur = silences(src)
    head = sil[0][1] if sil and sil[0][0] < 0.05 else 0.0
    tail = sil[-1][0] if sil and sil[-1][1] >= dur - 0.05 else dur
    interior = [s for s in sil if s[0] > head + 0.05 and s[1] < tail - 0.05]
    ranked = sorted(interior, key=lambda s: s[1] - s[0], reverse=True)
    cuts = sorted(ranked[:n - 1])
    if len(cuts) < n - 1:
        print(f"FAIL {node}: only {len(interior)} interior silences for {n} lines")
        sys.exit(2)
    ratio = 99.0
    if n > 1 and len(ranked) > n - 1:
        ratio = (ranked[n - 2][1] - ranked[n - 2][0]) / (ranked[n - 1][1] - ranked[n - 1][0])
    bounds = [head] + [x for c in cuts for x in c] + [tail]
    os.makedirs(outdir, exist_ok=True)
    lens = []
    for i in range(n):
        a = max(0.0, bounds[2 * i] - 0.06)
        b = min(dur, bounds[2 * i + 1] + 0.25)
        lens.append(round(b - a, 2))
        out = os.path.join(outdir, f"{node}_{i + 1}.wav")
        subprocess.run(["ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-ss", f"{a:.3f}", "-to", f"{b:.3f}",
                        "-i", src, "-af",
                        f"afade=t=in:d=0.02,afade=t=out:st={max(0, b - a - 0.08):.3f}:d=0.08,"
                        "loudnorm=I=-18:TP=-2:LRA=11",
                        "-ar", "24000", "-ac", "1", "-c:a", "pcm_s16le", out], check=True)
    flag = "OK " if ratio >= 1.4 else "WEAK"
    print(f"{flag} {node}: {n} lines, sep ratio {ratio:.2f}, lens {lens}")

main()
