"""Read the local JPEXS XFL archive without opening Animate or running ActionScript.

python -I tools/flash_rooms.py
python -I tools/flash_rooms.py --room 14 --frame 2
python -I tools/flash_rooms.py --symbol 834 --frame 1
python -I tools/flash_rooms.py --symbol 616 --frame 149
python -I tools/flash_rooms.py --puzzles
python -I tools/flash_rooms.py --symbol 909 --frame 2 --shapes
python -I tools/flash_rooms.py --cg
"""
import argparse
from pathlib import Path
import re
import sys
from xml.etree import ElementTree as ET
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[1]
FLASH = ROOT.parent / "pig3" / "flash"


def read_library(path):
    library = {}
    rooms = {}
    with ZipFile(path) as archive:
        document = ET.fromstring(archive.read("DOMDocument.xml"))
        backgrounds = {item.get("name")[7:] for item in document.findall(".//{*}DOMBitmapItem")
                       if item.get("frameRight") == "12000" and item.get("frameBottom") == "8000"}
        sounds = [(item.get("linkageClassName", "-"), item.get("href"))
                  for item in document.findall(".//{*}DOMSoundItem")]
        for name in archive.namelist():
            if not name.startswith("LIBRARY/") or not name.endswith(".xml"):
                continue
            root = ET.fromstring(archive.read(name))
            for node in root.iter():
                node.tag = node.tag.split("}")[-1]
            key = root.attrib["name"]
            library[key] = root
            match = re.match(r"fla_fla\._([1-6][1-9])_", root.get("linkageClassName", ""))
            if match:
                rooms[int(match[1])] = key
    return library, rooms, backgrounds, sounds


def frames(symbol, frame=None):
    for layer in symbol.findall("./timeline/DOMTimeline/layers/DOMLayer"):
        for key in layer.findall("./frames/DOMFrame"):
            # ActionScript frame numbers start at 1, XFL indices start at 0.
            start = int(key.get("index", "0")) + 1
            end = start + int(key.get("duration", "1")) - 1
            if frame is None or start <= frame <= end:
                yield str(start) if start == end else f"{start}-{end}", layer.get("name"), key


def bitmap_names(node):
    for element in node.iter():
        path = element.get("bitmapPath") or element.get("libraryItemName", "")
        if path.startswith("Bitmap "):
            yield path[7:]


def nested_images(library, symbol):
    """Follow shared backgrounds, including all states of nested clips."""
    pending = [symbol]
    seen = set()
    while pending:
        current = pending.pop()
        if current.get("name") in seen:
            continue
        seen.add(current.get("name"))
        yield from bitmap_names(current)
        for node in current.iter():
            ref = node.get("libraryItemName")
            if ref in library:
                pending.append(library[ref])


def overview(library, rooms, backgrounds, source):
    names = {int(num): name for num, name in
             re.findall(r'tt\[(\d+)\]\s*=\s*"([^"]+)"', source.read_text(encoding="utf-8"))
             if 11 <= int(num) <= 69}
    missing = names.keys() - rooms.keys()
    if missing:
        raise ValueError(f"Missing room symbols: {sorted(missing)}")
    print("房间\t名称\t元件\t直接位图\t嵌套600x400位图（含其他状态）\t顶层机关实例")
    for num, title in sorted(names.items()):
        symbol = library[rooms[num]]
        images = set(bitmap_names(symbol))
        nested = (set(nested_images(library, symbol)) & backgrounds) - images
        puzzles = {m[1] for node in symbol.iter()
                   if (m := re.fullmatch(r"(?:s_)?(m\d+(?:_.*)?)", node.get("name", "")))}
        print(num, title, rooms[num], " ".join(sorted(images)) or "-", " ".join(sorted(nested)) or "-",
              " ".join(sorted(puzzles)) or "-", sep="\t")


def show_cg(library):
    timeline = next(node for node in library.values()
                    if node.get("linkageClassName", "").startswith("fla_fla._图片剧情_"))
    existing = {p.stem for p in (ROOT / "assets/cg").iterdir() if p.is_file()}
    print("帧\t标签\tpig4 同名文件\t关联位图（含子元件所有状态）")
    for _, _, label in frames(timeline):
        if not label.get("name"):
            continue
        index = int(label.get("index", "0")) + 1
        images = set()
        for _, _, key in frames(timeline, index):
            images.update(nested_images(library, key))
        name = label.get("name")
        print(index, name, "有" if name in existing else "-", " ".join(sorted(images)) or "-", sep="\t")


def puzzle_index(library, rooms, source):
    """Index placed puzzle instances. AS may also create clips at runtime."""
    scripts = {}
    for path in (source.parent / "miti").glob("_*.as"):
        match = re.match(r"_(\d+)_", path.name)
        if match:
            scripts[int(match[1])] = path.name
    rows = []
    for room, symbol in rooms.items():
        for span, _, key in frames(library[symbol]):
            for item in key.iter("DOMSymbolInstance"):
                name = item.get("name", "")
                match = re.fullmatch(r"(?:s_)?m(\d+)(?:_.*)?", name)
                if not match:
                    continue
                number = int(match[1])
                target = item.get("libraryItemName", "")
                rows.append((number, room, span, name, target, scripts.get(number, "-")))
    print("机关\t房间\t房间帧\t实例\t元件\tAS 文件")
    for row in sorted(rows):
        print(*row, sep="\t")


def describe(library, symbol, frame, shapes=False):
    print(symbol.get("name"), symbol.get("linkageClassName", ""))
    for span, layer, key in frames(symbol, frame):
        prefix = f"{span:>7}  {layer}  "
        if key.get("name"):
            print(prefix + "label " + key.get("name"))
        for name in dict.fromkeys(bitmap_names(key)):
            print(prefix + name)
        for element in key.iter():
            target = element.get("libraryItemName", "")
            matrix = element.find("./matrix/Matrix")
            transform = " ".join(f"{k}={v}" for k, v in matrix.items()) if matrix is not None else ""
            if target.startswith("Symbol "):
                cls = library[target].get("linkageClassName", "") if target in library else "?"
                info = [element.get("name", "-"), "->", target, cls, transform]
                color = element.find("./color/Color")
                if color is not None:
                    info.extend(f"{k}={v}" for k, v in color.items())
                # Only expand direct bitmap wrappers. Child clips can play independently.
                if target in library:
                    keys = frames(library[target])
                    first = next(keys, None)
                    if first and first[0] == "1" and next(keys, None) is None:
                        info.extend(bitmap_names(first[2]))
                print(prefix + " ".join(filter(None, info)))
            elif element.tag in ("DOMStaticText", "DOMDynamicText", "DOMInputText"):
                value = "".join(t.text or "" for t in element.iter("characters"))
                print(prefix + f"text {element.get('name', '-')} {value!r} {transform}".rstrip())
            elif element.tag == "script" and element.text:
                print(prefix + " ".join(element.text.split()))
            elif shapes and element.tag == "DOMShape":
                # XFL edges are in twips (20 per pixel), before instance transforms.
                for node in element.iter():
                    if node.tag in ("FillStyle", "StrokeStyle", "SolidColor", "SolidStroke",
                                    "GradientEntry", "BitmapFill", "Edge"):
                        print(prefix + node.tag, *[f"{k}={v}" for k, v in node.items()])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fla", type=Path, default=FLASH / "泞之翼2.fla")
    parser.add_argument("--source", type=Path, default=ROOT / "flash_export/Room.as")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--room", type=int)
    group.add_argument("--symbol", type=int)
    group.add_argument("--puzzles", action="store_true", help="Map room puzzle instances to symbols and AS")
    group.add_argument("--cg", action="store_true", help="Story picture labels and bitmap candidates")
    group.add_argument("--sounds", action="store_true", help="Sound class to FLA filename")
    parser.add_argument("--frame", type=int, help="1-based local frame, includes held keyframes")
    parser.add_argument("--shapes", action="store_true", help="Include vector styles and raw XFL edges in twips")
    args = parser.parse_args()
    if args.shapes and args.room is None and args.symbol is None:
        parser.error("--shapes requires --room or --symbol")
    if args.frame is not None and (args.frame < 1 or args.room is None and args.symbol is None):
        parser.error("--frame requires a positive number and --room or --symbol")
    if not args.fla.is_file():
        parser.error(f"XFL archive not found: {args.fla}. Specify --fla.")
    library, rooms, backgrounds, sounds = read_library(args.fla)
    if args.puzzles:
        puzzle_index(library, rooms, args.source)
        return
    if args.cg:
        show_cg(library)
        return
    if args.sounds:
        for name, path in sounds:
            print(name, path, sep="\t")
        return
    if args.room is None and args.symbol is None:
        overview(library, rooms, backgrounds, args.source)
        return
    name = rooms.get(args.room) if args.room is not None else f"Symbol {args.symbol}"
    if name not in library:
        parser.error("Unknown room or symbol number")
    if args.frame is not None and not any(frames(library[name], args.frame)):
        parser.error("Frame outside this timeline")
    describe(library, library[name], args.frame, args.shapes)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    main()
