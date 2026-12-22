#!/usr/bin/env python3
"""Listen to renders in the browser and mark what sounds wrong.

Serves every WAV of a folder on this computer only. Marks are saved in
<folder>/marks.json as {render: [{start_s, end_s, kind, note}]}. A report
written by check_artifacts.py --sidecar next to a render adds its lyrics and
the faults found automatically.
"""
from __future__ import annotations

import argparse
import json
import re
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlsplit

PAGE = Path(__file__).resolve().with_name("index.html")
MAXIMUM_BODY = 1 << 20


class Review(BaseHTTPRequestHandler):
    folder: Path
    lock = threading.Lock()

    def log_message(self, *arguments: object) -> None:
        pass

    def renders(self) -> dict[str, Path]:
        found = sorted(self.folder.glob("*.wav"), key=lambda path: path.stat().st_mtime, reverse=True)
        return {path.name: path for path in found}

    def reply(self, status: int, body: bytes, kind: str, headers: dict[str, str] | None = None) -> None:
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        for name, value in (headers or {}).items():
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def reply_json(self, value: object, status: int = 200) -> None:
        self.reply(status, json.dumps(value, ensure_ascii=False).encode(), "application/json; charset=utf-8")

    def local(self) -> bool:
        """Refuse other sites that point their own name at this server."""
        host = self.headers.get("Host", "").rsplit(":", 1)[0]
        if host in ("localhost", "127.0.0.1"):
            return True
        self.reply_json({"error": "open this page as localhost"}, 403)
        return False

    def marks(self) -> dict[str, list[dict[str, object]]]:
        path = self.folder / "marks.json"
        return json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}

    def do_GET(self) -> None:
        if not self.local():
            return
        route = unquote(urlsplit(self.path).path)
        if route == "/":
            self.reply(200, PAGE.read_bytes(), "text/html; charset=utf-8")
        elif route == "/api/renders":
            marks = self.marks()
            self.reply_json([{"name": name, "marks": len(marks.get(name, []))} for name in self.renders()])
        elif route.startswith("/api/render/"):
            name = route.removeprefix("/api/render/")
            path = self.renders().get(name)
            if path is None:
                self.reply_json({"error": "no such render"}, 404)
                return
            sidecar = path.with_suffix(".check.json")
            report = json.loads(sidecar.read_text(encoding="utf-8")) if sidecar.is_file() else {}
            self.reply_json({
                "notes": report.get("notes", []),
                "faults": report.get("faults", []),
                "checked": bool(report),
                "marks": self.marks().get(name, []),
            })
        elif route.startswith("/audio/"):
            path = self.renders().get(route.removeprefix("/audio/"))
            if path is None:
                self.reply_json({"error": "no such render"}, 404)
                return
            self.reply(200, path.read_bytes(), "audio/wav")
        else:
            self.reply_json({"error": "not found"}, 404)

    def do_POST(self) -> None:
        if not self.local():
            return
        name = unquote(urlsplit(self.path).path).removeprefix("/api/marks/")
        size = int(self.headers.get("Content-Length", "0"))
        # The JSON type keeps other web pages from posting without asking first.
        if name not in self.renders() or self.headers.get_content_type() != "application/json" or size > MAXIMUM_BODY:
            self.reply_json({"error": "bad request"}, 400)
            return
        try:
            marks = [
                {
                    "start_s": round(float(mark["start_s"]), 3),
                    "end_s": round(float(mark["end_s"]), 3),
                    "kind": re.sub(r"[^a-z ]", "", str(mark["kind"]))[:20],
                    "note": str(mark.get("note", ""))[:500],
                }
                for mark in json.loads(self.rfile.read(size))
            ]
        except (ValueError, KeyError, TypeError):
            self.reply_json({"error": "bad marks"}, 400)
            return
        with self.lock:
            everything = self.marks()
            everything[name] = sorted(marks, key=lambda mark: mark["start_s"])
            path = self.folder / "marks.json"
            temporary = path.with_suffix(".tmp")
            temporary.write_text(json.dumps(everything, ensure_ascii=False, indent=2), encoding="utf-8")
            temporary.replace(path)
        self.reply_json({"saved": len(marks)})


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=Path, help="folder with the rendered WAV files")
    parser.add_argument("--port", type=int, default=8765)
    options = parser.parse_args()
    if not options.folder.is_dir():
        parser.error(f"{options.folder} is not a folder")
    Review.folder = options.folder.resolve()
    server = ThreadingHTTPServer(("127.0.0.1", options.port), Review)
    print(f"Open http://localhost:{options.port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
