#!/usr/bin/env python3
"""Turn the ElevenLabs audio set into the game's files.

The set (see GDD board 08, generated 19 Dec 2026) lives outside the repo as 48 kHz 16-bit
WAV, about 200 MB, in the project folder hollow-orchard-audio/final/. This script encodes
every file to Ogg Vorbis (the engine reads WAV and Ogg Vorbis) into assets/audio/, keeping
the folder layout and file names, so the game ships a few tens of MB instead.

    python3 tools/import_audio.py /path/to/hollow-orchard-audio/final

Needs ffmpeg with libvorbis. Quality 5 (~160 kbit/s stereo) for music and ambience, 4 for
everything else. Re-running only re-encodes files whose source is newer.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = os.path.normpath(os.path.join(HERE, "..", "assets", "audio"))


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    src_root = sys.argv[1]
    count = 0
    for folder, _, files in os.walk(src_root):
        rel = os.path.relpath(folder, src_root)
        for name in sorted(files):
            if not name.lower().endswith(".wav"):
                continue
            src = os.path.join(folder, name)
            out_dir = os.path.join(DEST, rel)
            os.makedirs(out_dir, exist_ok=True)
            dst = os.path.join(out_dir, os.path.splitext(name)[0] + ".ogg")
            if os.path.exists(dst) and os.path.getmtime(dst) >= os.path.getmtime(src):
                continue
            quality = "5" if rel.split(os.sep)[0] in ("music", "ambience") else "4"
            subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", src, "-c:a", "libvorbis", "-q:a", quality,
                            "-map_metadata", "-1", dst], check=True)
            count += 1
    print(f"encoded {count} files into {DEST}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
