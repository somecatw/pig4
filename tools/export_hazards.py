"""Rebuild Fall, Gas and Shadow timelines using the same XFL archive as the intro.

The six smoke PNGs in assets/cg/hazards are the composited frames of symbol 638.
"""
import json
from zipfile import ZipFile

from export_opening import CG, FLASH, color, layers, matrix


def alpha(item):
    return float(color(item).get("alphaMultiplier", 1))


def write(name, frames):
    rows = []
    previous = None
    for n, frame in enumerate(frames, 1):
        if frame != previous:
            rows.append(json.dumps({"frame": n, **frame}, separators=(",", ":")))
            previous = frame
    text = '{"fps":30,"end":%d,"keys":[\n  %s\n]}\n' % (n, ",\n  ".join(rows))
    (CG / "hazards" / f"{name}.json").write_bytes(text.encode("utf-8"))


def smoke(pulse, i, rect=None):
    frame = {"tint": "#%02x00ff00" % round(255 * alpha(pulse[i % len(pulse) + 1]))}
    if rect:
        frame.update(effect=f"hazards/smoke{i // 2 % 6}", effectRect=rect)
    return frame


def ending(archive, symbol, name, pulse):
    tracks = layers(archive, symbol)
    picture, title, shade = (tracks[f"Layer {n}"] for n in (5, 4, 6))
    for n in range(1, 194):
        if n not in picture:
            yield {"tint": "#%02x000000" % round(255 * alpha(shade[n]))}
            continue
        frame = {"image": "hazards/" + name, "gain": alpha(picture[n])}
        if symbol in (592, 640):
            rect = [100.95, 2.4, 404, 333] if symbol == 640 else None
            frame.update(smoke(pulse, n - 60, rect))
        if n in title:
            x, y, sx, sy = matrix(title[n])
            frame.update(overlay="hazards/over", alpha=alpha(title[n]),
                         overlayRect=[x, y, round(sx * 600, 3), round(sy * 400, 3)])
        yield frame


if __name__ == "__main__":
    with ZipFile(FLASH / "泞之翼2.fla") as source:
        pulse = layers(source, 590)["Layer 1"]
        write("green", (smoke(pulse, i) for i in range(30)))
        # One 30-frame light pulse and a 12-frame puff repeat together every 60 frames.
        write("mist", (smoke(pulse, i, [118, 170.2, 404, 333]) for i in range(60)))
        # HYJJ_A (587) and HYJJ_B (586) share the same visual tracks.
        for symbol, name in [(645, "fall"), (592, "gas_door"), (640, "gas_window"), (587, "shadow")]:
            write(name, ending(source, symbol, name, pulse))
