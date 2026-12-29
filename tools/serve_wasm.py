"""Serve the WebAssembly build on localhost with cross-origin isolation."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


class GameHandler(SimpleHTTPRequestHandler):
    extensions_map = {
        **SimpleHTTPRequestHandler.extensions_map,
        ".wasm": "application/wasm",
        ".js": "text/javascript",
        ".data": "application/octet-stream",
    }

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("build/wasm/www"))
    parser.add_argument("--port", type=int, default=18736)
    parser.add_argument("--target", default="pig4", choices=["pig4", "slidebench"])
    args = parser.parse_args()
    files = ["index.html", "qtloader.js"] + [args.target + ext for ext in (".js", ".wasm", ".data", ".worker.js")]
    if not all((args.root / f).is_file() for f in files):
        parser.error(f"Incomplete WebAssembly build in {args.root}")
    handler = partial(GameHandler, directory=str(args.root.resolve()))
    with ThreadingHTTPServer(("127.0.0.1", args.port), handler) as server:
        print(f"http://127.0.0.1:{server.server_port}/", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
