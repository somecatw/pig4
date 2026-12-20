"""Rebuild the two sparse CG timelines from the local JPEXS archive.

Run python -I tools/export_opening.py. The title graphic (615.png) is already
in assets/cg/opening. Omit the decorative number from the wake-up scene.
"""
import json
from pathlib import Path
from xml.etree import ElementTree as ET
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[1]
FLASH = ROOT.parent / "pig3/flash"
CG = ROOT / "assets/cg"
IMAGES = {598: "旅馆外景", 600: "opening/599", 602: "opening/601",
          604: "opening/603", 606: "青裙女孩", 608: "opening/607",
          610: "opening/609", 612: "推门", 614: "opening/613",
          653: "绿门", 654: "绿门", 657: "着火", 659: "倪丹", 663: "墙角"}


def layers(archive, symbol):
    root = ET.fromstring(archive.read(f"LIBRARY/Symbol {symbol}.xml"))
    result = {}
    for layer in root.findall(".//{*}DOMLayer"):
        track = result[layer.get("name")] = {}
        for key in layer.findall("./{*}frames/{*}DOMFrame"):
            start = int(key.get("index")) + 1
            instance = key.find("./{*}elements/{*}DOMSymbolInstance")
            if instance is not None:
                for n in range(start, start + int(key.get("duration", 1))):
                    track[n] = instance
    return result


def color(instance):
    node = instance.find("./{*}color/{*}Color")
    return node.attrib if node is not None else {}


def matrix(instance):
    m = instance.find("./{*}matrix/{*}Matrix")
    return [float(m.get(k, default)) for k, default in
            zip(("tx", "ty", "a", "d"), (0, 0, 1, 1))]


def export(archive, symbol, name, end):
    tracks = layers(archive, symbol)
    film = symbol == 616
    base = tracks["Layer 5" if film else "Layer 4"]
    title = tracks["Layer 3"] if film else {}
    shake = layers(archive, 654)["Layer 1"]
    previous = None
    rows = []
    for n in range(1, end + 1):
        frame = {}
        if n in base:
            item = base[n]
            ref = int(item.get("libraryItemName").split()[1])
            frame["image"] = IMAGES[ref]
            if ref == 659:
                # The horizontal flip is inside the bitmap fill of Symbol 659.
                frame["mirrorX"] = True
            x, y, sx, sy = matrix(item)
            if ref == 654:
                y += sy * matrix(shake[1 + (n - 34) % len(shake)])[1]
            if (x, y, sx, sy) != (0, 0, 1, 1):
                frame["rect"] = [round(v, 4) for v in (x, y, sx * 600, sy * 400)]
            c = color(item)
            gain = float(c.get("redMultiplier", 1))
            offset = [int(c.get(ch + "Offset", 0)) for ch in ("red", "green", "blue")]
            if any(offset):
                frame["add"] = "#%02x%02x%02x" % tuple(offset)
            if film and n in tracks["Layer 4"]:
                gain = 1 - float(color(tracks["Layer 4"][n]).get("alphaMultiplier", 1))
            if n in title:
                c = color(title[n])
                frame["overlay"] = "opening/615"
                frame["alpha"] = float(c.get("alphaMultiplier", 1))
                gain = float(c.get("redMultiplier", 1))
            if gain != 1:
                frame["gain"] = gain
        if frame != previous:
            rows.append(json.dumps({"frame": n, **frame}, ensure_ascii=False))
            previous = frame
    text = '{"fps": 30, "end": %d, "keys": [\n  %s\n]}\n' % (end, ",\n  ".join(rows))
    (CG / "opening" / f"{name}.json").write_bytes(text.encode("utf-8"))


if __name__ == "__main__":
    with ZipFile(FLASH / "泞之翼2.fla") as archive:
        assert ET.fromstring(archive.read("DOMDocument.xml")).get("frameRate") == "30"
        export(archive, 616, "film", 541)
        export(archive, 664, "dream", 278)
