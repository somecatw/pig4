"""Run python web/toy-probe/package.py to build a standalone Toy smoke test."""

from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

src = Path(__file__).resolve().parent
root = src.parents[1]
assembler = shutil.which("wasm-as") or root / "build/wasm-env/toolchain/upstream/bin/wasm-as.exe"
dest = root / "dist/pig4-toy-probe.zip"
dest.parent.mkdir(exist_ok=True)
with TemporaryDirectory(dir=dest.parent) as tmp:
    tmp = Path(tmp)
    for name in ("basic", "atomic"):
        subprocess.run([assembler, src / f"{name}.wat", "--enable-threads",
                        "-o", tmp / f"{name}.wasm"], check=True)
    with ZipFile(tmp / dest.name, "w", ZIP_DEFLATED) as z:
        for path in ("index.html", "probe.js", "probe.worker.js"):
            z.write(src / path, path)
        for path in ("basic.wasm", "atomic.wasm"):
            z.write(tmp / path, path)
        z.writestr("probe.data", b"PIG4\x00\x01\x80\xff")
    (tmp / dest.name).replace(dest)
print(dest, dest.stat().st_size, "bytes")
