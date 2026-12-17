#!/usr/bin/env python3
"""Download the photo-scanned models and materials of the sandbox's reading room (F7).

They come from Poly Haven (CC0) and are not part of the repository: about 190 MB goes into
build/showcase_assets, or the folder given. Files that are already there are kept.
The list, with sizes and checksums, is tools/showcase_assets.json. Standard library only.
"""
import hashlib
import json
import pathlib
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor

HERE = pathlib.Path(__file__).resolve().parent


def main() -> int:
    listing = json.loads((HERE / "showcase_assets.json").read_text(encoding="utf-8"))
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else HERE.parent / "build" / "showcase_assets").resolve()

    def fetch(entry):
        remote, local, size, md5 = entry
        path = (root / local).resolve()
        if not path.is_relative_to(root):
            raise ValueError(f"{local} is outside {root}")
        if path.is_file() and hashlib.md5(path.read_bytes()).hexdigest() == md5:
            return 0
        request = urllib.request.Request(listing["source"] + remote, headers={"User-Agent": "asset-fetch/1.0"})
        with urllib.request.urlopen(request, timeout=60) as response:
            data = response.read(size + 1)
        if hashlib.md5(data).hexdigest() != md5:
            raise ValueError(f"{local}: the download does not match its checksum")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return len(data)

    with ThreadPoolExecutor(6) as pool:
        sizes = list(pool.map(fetch, listing["files"]))
    print(f"{sum(1 for s in sizes if s)} files downloaded ({sum(sizes) / 1e6:.0f} MB), {sizes.count(0)} already there: {root}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
