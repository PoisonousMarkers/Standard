#!/usr/bin/env python3
"""A film from above of what wrackline_fight_lab wrote with --map and --trace.

    fight_film.py map.bin trace.jsonl film.mp4 [--from S] [--to S] [--every N] [--follow] [--sheet picture.jpg]

White: working. Yellow: curious. Red: after you. Blue: searching. A thin line goes to where it drives, a cone shows
where it looks, a ring means that it warns. You are green, with your bullets in green and theirs in red.
"""
import argparse
import json
import math
import subprocess

import numpy as np
from PIL import Image, ImageDraw, ImageFont

MOOD = [(235, 235, 235), (255, 215, 70), (255, 70, 50), (90, 160, 255)]
RADIUS = {"Drover": 1.1, "Bulwark": 2.0, "Locker": 0.75, "Picker": 0.55, "Lark": 0.6, "Gantry": 4.5,
          "Skua": 1.5, "Rookery": 1.8, "Heron": 0.7, "Gannet": 2.0, "Lurcher": 0.7, "Mantlet": 1.2, "Bailiff": 0.9, "Urchin": 0.65, "Conger": 0.5}


def read_map(path):
    raw = open(path, "rb").read()
    head, body = raw.split(b"\n", 1)
    n = head.split()
    w, h = int(n[0]), int(n[1])
    lo, cell, bounds = (float(n[2]), float(n[3])), float(n[4]), [float(v) for v in n[5:9]]
    grid = np.frombuffer(body, np.uint8, w * h).reshape(h, w)
    look = np.zeros((h, w, 3), np.uint8)
    look[grid == 0], look[grid == 1], look[grid == 2] = (38, 42, 44), (92, 92, 78), (150, 150, 145)
    return Image.fromarray(look), lo, cell, bounds


def main():
    p = argparse.ArgumentParser()
    p.add_argument("map"), p.add_argument("trace"), p.add_argument("film")
    p.add_argument("--from", dest="start", type=float, default=0.0)
    p.add_argument("--to", type=float, default=1.0e9)
    p.add_argument("--every", type=int, default=1)
    p.add_argument("--fps", type=int, default=20)
    p.add_argument("--follow", action="store_true", help="50 m around you instead of the whole site")
    p.add_argument("--sheet", help="also nine moments in one picture")
    o = p.parse_args()
    plan, lo, cell, bounds = read_map(o.map)
    frames = [json.loads(line) for line in open(o.trace)]
    frames = [f for f in frames if o.start <= f["t"] <= o.to][:: o.every]
    size = 900
    font = ImageFont.load_default(15)
    whole = max(bounds[2] - bounds[0], bounds[3] - bounds[1]) + 50.0
    span = 60.0 if o.follow else whole
    base = None
    trails, dead_from, pictures = {}, {}, []
    out = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{size}x{size}", "-r", str(o.fps), "-i", "-", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "21", o.film], stdin=subprocess.PIPE)
    wanted = {round(k * (len(frames) - 1) / 8) for k in range(9)}
    for n, f in enumerate(frames):
        me = f["player"]["at"]
        mid = (me[0], me[2]) if o.follow else (0.5 * (bounds[0] + bounds[2]), 0.5 * (bounds[1] + bounds[3]))
        left, top, scale = mid[0] - span / 2, mid[1] - span / 2, size / span
        if base is None or o.follow:
            a, b = (left - lo[0]) / cell, (top - lo[1]) / cell
            base = plan.transform((size, size), Image.Transform.EXTENT, (a, b, a + span / cell, b + span / cell), Image.Resampling.NEAREST)
        im = base.copy()
        d = ImageDraw.Draw(im, "RGBA")
        at = lambda q: ((q[0] - left) * scale, (q[2] - top) * scale)
        d.rectangle([at((bounds[0], 0, bounds[1])), at((bounds[2], 0, bounds[3]))], outline=(255, 255, 255, 40))
        for s in f.get("sounds", []):
            x, y = at(s)
            for r in (6, 12, 18):
                d.ellipse([x - r, y - r, x + r, y + r], outline=(255, 230, 120))
        for r in f.get("robots", []):
            x, y = at(r["at"])
            rad = max(RADIUS.get(r["kind"], 0.8) * scale, 4)
            colour = (90, 90, 90) if r["dead"] else MOOD[r["mood"]]
            trail = trails.setdefault(r["id"], [])
            trail.append(tuple(r["at"]))
            del trail[:-40]
            if len(trail) > 1:
                d.line([at(q) for q in trail], fill=colour + (90,), width=2)
            if not r["dead"]:
                if "to" in r:
                    d.line([x, y, *at(r["to"])], fill=colour + (110,), width=1)
                look = -math.degrees(r["look"]) - 90
                reach = 9 * scale
                d.pieslice([x - reach, y - reach, x + reach, y + reach], look - 30, look + 30, fill=colour + (28,))
            d.ellipse([x - rad, y - rad, x + rad, y + rad], fill=colour + (255,) if r["kind"] != "Lark" else None, outline=colour + (255,), width=2)
            nose = (x - math.sin(r["yaw"]) * rad, y - math.cos(r["yaw"]) * rad)
            d.line([x, y, *nose], fill=(0, 0, 0), width=2)
            if r["warns"] and not r["dead"]:
                d.ellipse([x - rad - 6, y - rad - 6, x + rad + 6, y + rad + 6], outline=(255, 60, 40), width=3)
            d.text((x + rad + 3, y - 8), f"{r['kind'][:3]}{r['id']}", fill=colour + (200,), font=font)
        for b in f.get("bullets", []):
            d.line([*at(b[0]), *at(b[1])], fill=(255, 110, 80) if b[2] else (120, 255, 140), width=2)
        for kind, q in f.get("events", []):
            x, y = at(q)
            d.ellipse([x - 9, y - 9, x + 9, y + 9], outline=(255, 160, 60), width=2)
        x, y = at(me)
        d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=(80, 235, 120))
        yaw = f["player"]["yaw"]
        d.line([x, y, x - math.sin(yaw) * 26, y - math.cos(yaw) * 26], fill=(80, 235, 120), width=2)
        d.text((10, 8), f"{f['t']:6.1f} s   damage {f['player']['hurt']:.0f}", fill=(255, 255, 255), font=font)
        out.stdin.write(im.tobytes())
        if n in wanted:
            pictures.append(im)
    out.stdin.close()
    out.wait()
    if o.sheet:
        sheet = Image.new("RGB", (1500, 1500))
        for i, im in enumerate(pictures[:9]):
            sheet.paste(im.resize((498, 498), Image.Resampling.LANCZOS), (500 * (i % 3), 500 * (i // 3)))
        sheet.save(o.sheet, quality=88)


if __name__ == "__main__":
    main()
