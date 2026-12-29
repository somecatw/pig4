"""Offline P4B1 size experiment. Requires Python 3.10+, numpy and Pillow (WebP).

  python tools/asset_bundle.py build/web.p4b --quality 85
  python tools/asset_bundle.py build/opaque.p4b --quality 85 --opaque
  python tools/asset_bundle.py build/lossless.p4b
  python tools/asset_bundle.py build/web.p4b --verify

Header <4sI>, zlib-compressed UTF-8 JSON index, then independent payloads.
Each path maps to [offset from payload start, length, CRC32 of payload, codec,
optional base path]. raw/zlib return file bytes. webp, webp-rgb and delta
return pixels. Experimental webp-rgb omits alpha for MTL textures only.
delta = zlib of row-major RGBA8 differences modulo 256. Its base is always
a standalone PNG, so random access requires at most one extra texture.
No changes to the source assets or the game's runtime loader.
"""

import argparse
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
from io import BytesIO
import json
from pathlib import Path
import shutil
import struct
import tempfile
import zlib

import numpy as np
from PIL import Image


ROOT = Path(__file__).resolve().parents[1] / "assets"
HEADER = struct.Struct("<4sI")


def inventory():
    """Mirror the runtime asset list, selecting hotel PNGs by material use."""
    hotel = ROOT / "hotel"
    paths = {ROOT / "items.json"}
    for folder in ("cg", "chara", "fonts", "images", "story"):
        paths.update(p for p in (ROOT / folder).rglob("*") if p.is_file())
    paths.update([hotel / "shared/dart.obj", hotel / "shared/Line107_VRayAOMap-01.png"])
    for p in hotel.rglob("*"):
        if (hotel / "dev") in p.parents or not p.is_file():
            continue
        if p.name.endswith((".json", "_engine.obj", "_engine.mtl")) or (
                p.parent.name == "sprites" and p.suffix == ".png"):
            paths.add(p)
    textures = set()
    for mtl in sorted(paths):
        if mtl.suffix != ".mtl":
            continue
        for line in mtl.read_text(encoding="utf-8").splitlines():
            fields = line.split(maxsplit=1)
            if not fields or fields[0] != "map_Kd":
                continue
            p = (mtl.parent / fields[1].strip()).resolve()
            textures.add(p)
            lit = p.with_name(p.stem + "_lit" + p.suffix)
            if lit.is_file():
                textures.add(lit)
    def names(files):
        return [p.relative_to(ROOT).as_posix() for p in sorted(files)]
    return names(paths - textures), names(textures)


def rgba(data):
    with Image.open(BytesIO(data)) as image:
        return np.asarray(image.convert("RGBA"))


def encode_texture(name, quality, opaque):
    data = (ROOT / name).read_bytes()
    with Image.open(BytesIO(data)) as image:
        pixels = np.asarray(image.convert("RGBA"))
        if quality is not None:
            buf = BytesIO()
            encoder_input = image.convert("RGB") if opaque else image
            encoder_input.save(buf, "WEBP", quality=quality, method=3, exact=True)
            if buf.tell() < len(data):
                return name, pixels, "webp-rgb" if opaque else "webp", buf.getvalue()
    return name, pixels, "raw", data


def build(dest, quality, jobs, opaque):
    ordinary, textures = inventory()
    index = {}
    sizes = Counter()
    signatures = defaultdict(list)
    bases = defaultdict(list)
    independent = 0

    @lru_cache(maxsize=24)
    def original(name):
        return rgba((ROOT / name).read_bytes())

    with tempfile.TemporaryFile(dir=dest.parent) as payload:
        def add(name, codec, data, *base):
            index[name] = [payload.tell(), len(data), zlib.crc32(data), codec, *base]
            payload.write(data)
            sizes[codec] += len(data)

        for name in ordinary:
            data = (ROOT / name).read_bytes()
            packed = zlib.compress(data, 9)
            if len(packed) < len(data):
                add(name, "zlib", packed)
            else:
                add(name, "raw", data)
        print("Non-material payload:", payload.tell(), flush=True)
        with ThreadPoolExecutor(jobs) as pool:
            # Limit the number of decoded textures in flight.
            for start in range(0, len(textures), jobs * 2):
                batch = textures[start:start + jobs * 2]
                for name, pixels, codec, data in pool.map(
                        lambda path: encode_texture(path, quality, opaque), batch):
                    independent += len(data)
                    shape = pixels.shape
                    sy, sx = (max(1, d // 24) for d in shape[:2])
                    sig = pixels[::sy, ::sx].astype(np.int16)
                    if bases[shape]:
                        scores = np.abs(np.stack(signatures[shape]) - sig).sum(axis=(1, 2, 3))
                        nearest = int(scores.argmin())
                        ref = bases[shape][nearest]
                        residual = (pixels - original(ref)).tobytes()
                        delta = zlib.compress(residual, 5)
                        if len(delta) + len(ref.encode()) + 4 < len(data):
                            add(name, "delta", delta, ref)
                            continue
                    add(name, codec, data)
                    if codec == "raw":
                        bases[shape].append(name)
                        signatures[shape].append(sig)

        meta = zlib.compress(json.dumps(index, ensure_ascii=False,
                                       separators=(",", ":")).encode(), 9)
        print("Independent textures:", independent, "Index:", len(meta) + HEADER.size)
        print("Payload by codec:", dict(sizes))
        payload.seek(0)
        with dest.open("wb") as out:
            out.write(HEADER.pack(b"P4B1", len(meta)))
            out.write(meta)
            shutil.copyfileobj(payload, out)


def verify(path):
    ordinary, textures = map(set, inventory())
    with path.open("rb") as f:
        magic, size = HEADER.unpack(f.read(HEADER.size))
        if magic != b"P4B1":
            raise ValueError("Invalid P4B1 header")
        index = json.loads(zlib.decompress(f.read(size)))
        start = f.tell()
        if index.keys() != ordinary | textures:
            raise ValueError("Asset inventory mismatch")

        def read(name):
            offset, length, crc, codec, *base = index[name]
            f.seek(start + offset)
            data = f.read(length)
            if len(data) != length or zlib.crc32(data) != crc:
                raise ValueError(f"Damaged payload: {name}")
            if codec == "raw":
                return data
            if codec == "zlib":
                return zlib.decompress(data)
            if name in textures and codec in ("webp", "webp-rgb"):
                return rgba(data)
            if name in textures and codec == "delta" and index[base[0]][3] == "raw":
                pixels = rgba(read(base[0]))
                diff = np.frombuffer(zlib.decompress(data), np.uint8).reshape(pixels.shape)
                return pixels + diff
            raise ValueError(f"Invalid codec or base: {name}")

        offset = 0
        total_error = samples = 0
        worst = []
        for name, entry in index.items():
            pos, length, _, codec = entry[:4]
            if pos != offset:
                raise ValueError(f"Invalid offset: {name}")
            offset += length
            got = read(name)
            source = (ROOT / name).read_bytes()
            if codec in ("webp", "webp-rgb"):
                src = rgba(source)
                alpha_ok = (np.all(got[:, :, 3] == 255) if codec == "webp-rgb"
                            else np.array_equal(src[:, :, 3], got[:, :, 3]))
                if src.shape != got.shape or not alpha_ok:
                    raise ValueError(f"Shape or alpha mismatch: {name}")
                visible = src[:, :, 3] > 0
                err = src[visible, :3].astype(np.int16) - got[visible, :3]
                abs_error = int(np.abs(err).sum())
                total_error += abs_error
                samples += err.size
                if err.size:
                    worst.append((abs_error / err.size, name))
            elif codec == "delta":
                if not np.array_equal(got, rgba(source)):
                    raise ValueError(f"Pixel mismatch: {name}")
            elif got != source:
                raise ValueError(f"Byte mismatch: {name}")
        if start + offset != path.stat().st_size:
            raise ValueError("File length mismatch")
        print("Verified:", len(index), "entries,", dict(Counter(e[3] for e in index.values())))
        if samples:
            print("WebP visible RGB MAE:", round(total_error / samples, 3))
            for mae, name in sorted(worst, reverse=True)[:3]:
                print(f"  {mae:.3f} {name}")
        print("Bundle bytes:", start + offset, "Remaining to 50 MB:", 50_000_000 - start - offset)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--quality", type=int, choices=range(101), metavar="0..100")
    parser.add_argument("--opaque", action="store_true",
                        help="Omit material alpha for size testing (may affect mipmaps)")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    dest = args.bundle.resolve()
    if args.verify:
        verify(dest)
        return
    if args.opaque and args.quality is None:
        parser.error("--opaque requires --quality")
    if args.jobs < 1 or dest.suffix != ".p4b" or ROOT in dest.parents:
        parser.error("Use a .p4b outside assets/ and a positive job count")
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        candidate = Path(tmp) / dest.name
        build(candidate, args.quality, args.jobs, args.opaque)
        verify(candidate)
        candidate.replace(dest)


if __name__ == "__main__":
    main()
