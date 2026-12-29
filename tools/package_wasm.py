"""Archive only the files loaded by web/index.html, at the ZIP root."""

import argparse
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile


FILES = ("index.html", "qtloader.js", "pig4.js", "pig4.worker.js", "pig4.wasm", "pig4.data")


def package(build):
    dest = build / "pig4-web.zip"
    tmp = dest.with_suffix(".zip.tmp")
    with ZipFile(tmp, "w", compression=ZIP_DEFLATED, compresslevel=9) as archive:
        for filename in FILES:
            archive.write(build / "www" / filename, filename)
    with ZipFile(tmp) as archive:
        bad = archive.testzip()
        if bad:
            raise ValueError(f"CRC check failed for {bad}")
    tmp.replace(dest)
    print(f"{dest}: {dest.stat().st_size:,} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    package(parser.parse_args().build)
