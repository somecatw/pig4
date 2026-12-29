"""Prepare the Emscripten preload tree. Source assets are never modified."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import os
from pathlib import Path
import shutil


ROOT = Path(__file__).resolve().parents[1]
HOTEL = Path("assets/hotel")


def webp(source, dest, quality):
    from PIL import Image

    tmp = dest.with_suffix(".tmp")
    with Image.open(ROOT / source) as image:
        image.save(tmp, "WEBP", quality=quality, method=4, exact=True)
    tmp.replace(dest)


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def stage(build, inputs, quality):
    if not inputs or any(not p.is_relative_to("assets") or ".." in p.parts for p in inputs):
        raise ValueError("Expected a CMake manifest of paths relative to the source tree under assets/")
    stage_dir = build / "web-assets"
    cache = build / f"webp-q{quality}"
    if quality:
        from PIL import features
        if not features.check("webp"):
            raise RuntimeError("Install Pillow with WebP support or use -DPIG4_WEBP=OFF")
        cache.mkdir(exist_ok=True)

    # Only hotel material PNGs are addressed via map_Kd. Inventory icons,
    # room sprites and the dart's AO map are opened by name.
    candidates = {p for p in inputs if p.is_relative_to(HOTEL) and p.suffix == ".png"
                  and p.parent.name != "sprites" and p != HOTEL / "shared/Line107_VRayAOMap-01.png"}
    mtls = {}
    pairs = {}
    for mtl in sorted(p for p in inputs if p.suffix == ".mtl"):
        lines = (ROOT / mtl).read_text(encoding="utf-8").splitlines()
        refs = {}
        for n, line in enumerate(lines):
            fields = line.split()
            if fields[:1] != ["map_Kd"]:
                continue
            if len(fields) != 2:
                raise ValueError(f"{mtl}:{n+1}: invalid texture reference {line}")
            texture = (ROOT / mtl.parent / fields[1]).resolve().relative_to(ROOT)
            if texture not in inputs:
                raise ValueError(f"{mtl}:{n+1}: missing texture {texture}")
            lit = texture.with_stem(texture.stem + "_lit")
            pairs[texture] = (texture, lit) if lit in inputs else (texture,)
            refs[n] = texture
        mtls[mtl] = lines, refs

    textures = sorted({p for group in pairs.values() for p in group})
    if quality:
        encoded = {p: cache / (digest(ROOT / p) + ".webp") for p in textures}
        jobs = {dest: p for p, dest in encoded.items() if not dest.exists()}
        with ThreadPoolExecutor(6) as workers:
            futures = [workers.submit(webp, p, dest, quality) for dest, p in jobs.items()]
            for future in futures:
                future.result()

    files = {p: ROOT / p for p in inputs - candidates - mtls.keys()}
    for font in ("NotoSansSC.ttf", "OFL.txt"):
        files[Path("assets/fonts") / font] = ROOT / "web/fonts" / font

    # RoomManager discovers *_lit by replacing the stem of the resolved
    # material path. Always choose a codec and deduplicate as a pair.
    remap = {}
    seen = {}
    for main, group in sorted(pairs.items()):
        sources = [ROOT / p for p in group]
        if quality and sum(encoded[p].stat().st_size for p in group) < sum(p.stat().st_size for p in sources):
            sources = [encoded[p] for p in group]
        key = tuple(map(digest, sources))
        if key not in seen:
            seen[key] = main.with_suffix(sources[0].suffix)
            for path, source in zip(group, sources):
                files[path.with_suffix(source.suffix)] = source
        remap[main] = seen[key]

    for path, source in files.items():
        dest = stage_dir / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, dest)
    for path, (lines, refs) in mtls.items():
        for n, texture in refs.items():
            relative = Path(os.path.relpath(remap[texture], path.parent))
            lines[n] = "map_Kd " + relative.as_posix()
        dest = stage_dir / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text("\n".join(lines) + "\n", encoding="utf-8")

    # --preload-file includes everything under assets, including old formats.
    for old in (stage_dir / "assets").rglob("*"):
        rel = old.relative_to(stage_dir)
        if old.is_file() and rel not in files and rel not in mtls:
            old.unlink()
    print(f"Web assets: {len(candidates - set(textures))} unused PNGs omitted, "
          f"{len(pairs) - len(seen)} duplicate materials, "
          f"{sum(p.suffix == '.webp' for p in files)} WebP files")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--quality", type=int, default=95, choices=range(101), metavar="0..100")
    args = parser.parse_args()
    paths = {Path(line) for line in args.manifest.read_text(encoding="utf-8").splitlines() if line}
    stage(args.manifest.resolve().parent, paths, args.quality)
