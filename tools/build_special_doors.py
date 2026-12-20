"""Generate the hotel's two special door leaves and bake their static lighting.

Run with python -I tools/build_special_doors.py (NumPy, Pillow). Coordinates
match PH_DOOR: 14.6 wide, 30 high, handle on -X, hinge on +X.
"""
from pathlib import Path

import numpy as np
from PIL import Image


PROPS = Path(__file__).resolve().parents[1] / "assets/hotel/shared/props"
PALETTE = {
    "green": (48, 85, 55), "iron": (114, 115, 113),
    "rim": (126, 127, 122), "gasket": (39, 39, 36),
    "steel": (105, 104, 98), "knob": (100, 96, 64),
    "bar": (138, 137, 128), "bronze": (81, 74, 52),
}


def rect(x, y, z, w, h):
    return np.array([[-w, -h, 0], [w, -h, 0], [w, h, 0], [-w, h, 0]]) / 2 + (x, y, z)


def bridge(a, b, finish):
    for i in range(len(a)):
        j = (i + 1) % len(a)
        yield np.array([a[i], a[j], b[j], b[i]]), finish


def profile(x, y, levels):
    """Successive rectangular contours (width, height, depth, surface)."""
    previous = None
    for w, h, z, finish in levels:
        ring = rect(x, y, z, w, h)
        if previous is not None:
            yield from bridge(previous, ring, finish)
        previous = ring
    yield previous, finish


def turned(x, y, levels, sides=16):
    theta = np.arange(sides) * (2 * np.pi / sides)
    circle = np.stack([np.cos(theta), np.sin(theta), np.zeros(sides)], axis=1)
    previous = None
    for z, radius, finish in levels:
        ring = circle * radius + (x, y, z)
        if previous is not None:
            yield from bridge(previous, ring, finish)
        previous = ring
    # Close the cap with a fan of quads.
    for i in range(1, sides - 1, 2):
        yield previous[[0, i, i + 1, i + 2]], finish


def green_front():
    # Four recessed panels, separated by a wide lock rail.
    for x in (-3.61, 3.61):
        for y in (7.54, 22.46):
            yield from profile(x, y, [
                (7.22, 14.92, .49, "green"), (4.84, 10.96, .49, "green"),
                (4.73, 10.85, .45, "green"), (4.58, 10.70, .24, "green"),
                (4.42, 10.54, .20, "green")])
    yield from turned(-5.93, 14.2, [
        (.48, .67, "bronze"), (.57, .67, "bronze"), (.64, .58, "knob"),
        (.64, .32, "bronze"), (.96, .29, "bronze"), (1.08, .49, "knob"),
        (1.31, .59, "knob"), (1.57, .55, "knob"), (1.74, .40, "knob"),
        (1.80, .20, "knob")])


def iron_front():
    yield from profile(0, 15, [
        (14.44, 29.84, .49, "rim"), (13.60, 29.00, .49, "rim"),
        (13.48, 28.88, .41, "gasket"), (13.34, 28.74, .41, "gasket"),
        (13.20, 28.60, .45, "iron")])
    # Uprights and crossbar cast shadows into the baked enamel. The asymmetric
    # latch cylinder also keeps the engine's centroid-based hinge on +X.
    for x in (-5.79, 5.79):
        yield from profile(x, 14, [
            (1.34, 4.56, .44, "gasket"), (1.34, 4.56, .54, "gasket"),
            (1.19, 4.42, .54, "steel"), (1.19, 4.42, .92, "steel"),
            (1.01, 4.24, 1.02, "bar")])
        yield from profile(x, 12.49, [
            (.95, 1.14, 1, "steel"), (.95, 1.14, 1.62, "steel"),
            (.82, 1.01, 1.70, "bar")])
        for y in (15.81, 13.37):
            yield from turned(x, y, [(1, .103, "gasket"), (1.06, .075, "steel")], 8)
    yield rect(0, 12.5, 1.22, 11.04, .76)[::-1], "steel"
    yield from profile(0, 12.5, [
        (11.04, .76, 1.22, "steel"), (11.04, .76, 1.63, "steel"),
        (11.04, .62, 1.71, "bar")])
    yield from turned(-5.79, 14.61, [
        (1, .35, "gasket"), (1.11, .35, "steel"), (1.17, .29, "bar")])
    yield from profile(-5.79, 14.61, [
        (.069, .32, 1.17, "gasket"), (.069, .32, 1.19, "gasket")])


def leaf(kind):
    yield from bridge(rect(0, 15, -.41, 14.6, 30), rect(0, 15, .41, 14.6, 30), kind)
    for side in (1, -1):
        front = green_front() if kind == "green" else iron_front()
        edge = bridge(rect(0, 15, .41, 14.6, 30), rect(0, 15, .49, 14.44, 29.84), kind)
        for group in (edge, front):
            for quad, finish in group:
                yield quad[::side] * (1, 1, side), finish


def shade(pos, normal, finish, rng):
    x, y, z = pos.transpose(2, 0, 1)
    nx, ny, nz = normal
    nz = abs(nz)
    light = max(0, -.32 * nx + .69 * ny + .65 * nz)
    gain = .49 + .64 * light + .19 * y / 30
    if finish in ("green", "iron", "rim"):
        # Contact at the frame, sill, panel recesses and hardware.
        border = np.minimum(7.3 - abs(x), np.minimum(y, 30 - y))
        gain *= 1 - .32 * np.exp(-border / .46)
        gain *= 1 - .13 * np.exp(-y / 4)
        if finish == "green":
            dx, dy = 2.21 - abs(abs(x) - 3.61), 5.27 - abs(abs(y - 15) - 7.46)
            gain *= 1 - .41 * np.exp(-np.maximum(0, np.minimum(dx, dy)) / .27) * (abs(z) < .24)
            gain *= 1 - .46 * np.exp(-((x + 5.75) ** 2 + (y - 13.77) ** 2) / .71)
        else:
            gain += .085 * np.cos(.38 * x - .075 * y)
            dx = np.maximum(0, abs(abs(x - .18) - 5.79) - .58)
            dy = np.maximum(0, abs(y - 13.53) - 2.19)
            gain *= 1 - .52 * np.exp(-(dx * dx + dy * dy) / .18)
            gain *= 1 - .46 * np.exp(-((y - 11.51) / .66) ** 2) * (abs(x) < 5.84)
            gain *= 1 - .17 * np.exp(-abs(border - .64) / .21)
    else:
        # Broad reflected ceiling light on the metal fittings.
        gain += .78 * max(0, -.28 * nx + .47 * ny + .836 * nz) ** 18
        gain += .14 * np.sin(1.15 * x + .45 * y)
    grain = rng.normal(0, 1.55, x.shape)
    return np.clip(gain[..., None] * PALETTE[finish] + grain[..., None], 0, 255)


def build(kind):
    # Each quad has its own padded UV island, including the reverse side.
    size, pad = 1024, 3
    atlas = np.zeros((size, size, 3), dtype=np.uint8)
    rng = np.random.default_rng(34)
    islands = []
    for quad, finish in leaf(kind):
        lengths = np.linalg.norm(np.roll(quad, -1, axis=0) - quad, axis=1)
        w, h = np.ceil(np.maximum(lengths[:2], lengths[2:]) * 20).astype(int) + 1
        if w > h:
            w, h, quad = h, w, np.roll(quad, 1, axis=0)
        islands.append((w, h, quad, finish))
    name = f"door_{kind}_engine"
    obj = [f"mtllib {name}.mtl", f"o {name}", f"usemtl {kind}"]
    skyline = np.zeros(size, dtype=int)
    for i, (w, h, quad, finish) in enumerate(sorted(islands, key=lambda it: -it[1])):
        span = w + 2 * pad
        heights = np.lib.stride_tricks.sliding_window_view(skyline, span).max(axis=1)
        left = heights.argmin()
        top = heights[left]
        if top + h + 2 * pad > size:
            raise ValueError(f"{kind} UV atlas full")
        skyline[left:left+span] = top + h + 2 * pad
        a, b, c, d = quad
        normal = np.cross(b - a, d - a)
        normal /= np.linalg.norm(normal)
        u = np.linspace(0, 1, w)[None, :, None]
        v = np.linspace(0, 1, h)[:, None, None]
        pos = (1 - v) * (a + u * (b - a)) + v * (d + u * (c - d))
        rgb = shade(pos, normal, finish, rng)
        atlas[top:top+h+2*pad, left:left+w+2*pad] = np.pad(
            rgb, ((pad, pad), (pad, pad), (0, 0)), mode="edge")
        for (x, y, z), (s, t) in zip(quad, [(0, 0), (w-1, 0), (w-1, h-1), (0, h-1)]):
            obj.append(f"v {x:.5f} {y:.5f} {z:.5f}")
            obj.append(f"vt {(left+pad+s+.5)/size:.7f} {1-(top+pad+t+.5)/size:.7f}")
        obj.append("f " + " ".join(f"{j}/{j}" for j in range(i*4+1, i*4+5)))
    (PROPS / f"{name}.obj").write_text("\n".join(obj) + "\n", encoding="ascii")
    (PROPS / f"{name}.mtl").write_text(
        f"newmtl {kind}\nKd 1 1 1\nmap_Kd {name}.png\n", encoding="ascii")
    Image.fromarray(atlas).save(PROPS / f"{name}.png")
    print(name, len(islands) * 2, "triangles")


if __name__ == "__main__":
    for material in ("green", "iron"):
        build(material)
