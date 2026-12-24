#!/usr/bin/env python3
"""lessutau: edit a UST, render it with lessampler and compare the results in the browser.

Test tooling for this computer only. The page is a React app in web/; build it
once with `npm install && npm run build` there. Songs are never changed in
place: edits are saved as new files in the work folder.
"""
from __future__ import annotations

import argparse
import json
import mimetypes
import os
import re
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit

from jobs import Renders, find_models
from song import Banks, analyze_song, clean_song, one_line, read_song, ust_bytes
from lessampler_host.expression import default_expression
from lessampler_host.ust import read_text

ROOT = Path(__file__).resolve().parents[2]
PAGE = Path(__file__).resolve().parent / "web" / "dist"
MAXIMUM_BODY = 32 << 20
MASTERS = ("none", "natural", "warm", "power")
RESCAN_S = 10.0


def bank_name(folder: Path) -> str:
    character = folder / "character.txt"
    if character.is_file():
        match = re.search(r"^name\s*[=:]\s*(.+)$", read_text(character), re.MULTILINE | re.IGNORECASE)
        if match:
            return one_line(match.group(1), 60)
    return folder.name


def song_name(path: Path) -> str:
    """The file name, with the project it says it belongs to: many songs are called main.ust."""
    match = re.search(r"^ProjectName=(.+)$", read_text(path)[:4000], re.MULTILINE)
    project = one_line(match.group(1), 60) if match else ""
    return f"{path.stem} ({project})" if project and project != path.stem else path.stem


class Library:
    """The songs and voicebanks below the folders given on the command line."""

    def __init__(self, songs: list[Path], banks: list[Path], saved: Path) -> None:
        self.saved = saved
        saved.mkdir(parents=True, exist_ok=True)
        self.song_roots = [saved, *songs]
        self.bank_roots = banks
        self.lock = threading.Lock()
        self.scanned = 0.0
        self.songs: dict[str, Path] = {}
        self.banks: dict[str, Path] = {}

    def scan(self, force: bool = False) -> None:
        with self.lock:
            if not force and time.monotonic() - self.scanned < RESCAN_S and self.scanned:
                return
            self.songs = {
                str(path.relative_to(root.parent)): path for root in self.song_roots for path in sorted(root.rglob("*.ust"))
            }
            banks = {}
            for root in self.bank_roots:
                for folder, below, files in os.walk(root):
                    # The folder with character.txt is the voicebank, whatever lies below it.
                    if "oto.ini" in files or "character.txt" in files:
                        below.clear()
                        path = Path(folder)
                        if next(path.rglob("oto.ini"), None) is not None:
                            banks[str(path.relative_to(root.parent))] = path
            self.banks = banks
            self.scanned = time.monotonic()

    def listing(self) -> dict[str, object]:
        self.scan(force=True)
        return {
            "songs": [{"id": name, "name": path.stem if path.parent == self.saved else song_name(path), "saved": path.parent == self.saved} for name, path in self.songs.items()],
            "banks": [{"id": name, "name": bank_name(path)} for name, path in self.banks.items()],
        }

    def find(self, kind: str, name: object) -> Path:
        self.scan()
        found = getattr(self, kind).get(name)
        if found is None:
            self.scan(force=True)
            found = getattr(self, kind).get(name)
        if found is None:
            raise ValueError(f"unknown {kind.removesuffix('s')}: {name}")
        return found

    def save(self, name: object, data: bytes, replace: bool) -> str:
        stem = re.sub(r'[\\/:*?"<>|]', "_", one_line(name, 80)).strip(". ") or "song"
        path = self.saved / f"{stem}.ust"
        number = 2
        while not replace and path.exists():
            path = self.saved / f"{stem}-{number}.ust"
            number += 1
        temporary = path.with_suffix(".tmp")
        temporary.write_bytes(data)
        temporary.replace(path)
        self.scan(force=True)
        return str(path.relative_to(self.saved.parent))


class App(BaseHTTPRequestHandler):
    library: Library
    renders: Renders
    banks: Banks
    page: Path = PAGE

    def log_message(self, *arguments: object) -> None:
        pass

    def reply(self, status: int, body: bytes, kind: str, headers: dict[str, str] | None = None) -> None:
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        for name, value in (headers or {}).items():
            self.send_header(name, value)
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def reply_json(self, value: object, status: int = 200) -> None:
        self.reply(status, json.dumps(value, ensure_ascii=False).encode(), "application/json; charset=utf-8")

    def local(self) -> bool:
        """Refuse other sites that point their own name at this server."""
        host = self.headers.get("Host", "").rsplit(":", 1)[0]
        if host in ("localhost", "127.0.0.1"):
            return True
        self.reply_json({"error": "open this page as localhost"}, 403)
        return False

    def do_GET(self) -> None:
        if self.local():
            self.answer(self.get, unquote(urlsplit(self.path).path))

    def do_POST(self) -> None:
        if not self.local():
            return
        size = int(self.headers.get("Content-Length", "0"))
        kind = self.headers.get_content_type()
        # Neither type can be posted by another web page without asking first.
        if kind not in ("application/json", "application/octet-stream") or size > MAXIMUM_BODY:
            self.reply_json({"error": "bad request"}, 400)
            return
        body = self.rfile.read(size)
        self.answer(self.post, unquote(urlsplit(self.path).path), body)

    def answer(self, handler, *arguments: object) -> None:
        try:
            handler(*arguments)
        except KeyError as error:
            self.reply_json({"error": f"not found: {error}"}, 404)
        except (ValueError, TypeError, OverflowError) as error:
            self.reply_json({"error": str(error)}, 400)
        except SystemExit as error:  # The host reports problems of a song this way.
            self.reply_json({"error": str(error)}, 422)

    def get(self, route: str) -> None:
        if route == "/api/library":
            engine = self.renders.lessampler
            built = engine.stat().st_mtime if engine.is_file() else None
            self.reply_json({**self.library.listing(), "engines": self.renders.engine_list(), "built": built})
        elif route.startswith("/api/song/"):
            path = self.library.find("songs", route.removeprefix("/api/song/"))
            self.reply_json(read_song(path))
        elif route == "/api/renders":
            self.reply_json(self.renders.list())
        elif route.startswith("/api/render/"):
            name, _, wanted = route.removeprefix("/api/render/").partition("/")
            path = self.renders.file(name, wanted)
            if path is None:
                raise KeyError(wanted)
            self.reply(200, path.read_bytes(), "audio/wav" if path.suffix == ".wav" else "application/json")
        elif not route.startswith("/api/"):
            self.static(route)
        else:
            raise KeyError(route)

    def static(self, route: str) -> None:
        if not (self.page / "index.html").is_file():
            self.reply(503, b"The page is not built: run npm install && npm run build in test/lessutau/web", "text/plain")
            return
        path = (self.page / (route.lstrip("/") or "index.html")).resolve()
        if not path.is_relative_to(self.page.resolve()) or not path.is_file():
            raise KeyError(route)
        self.reply(200, path.read_bytes(), mimetypes.guess_type(path.name)[0] or "application/octet-stream")

    def post(self, route: str, body: bytes) -> None:
        if route.startswith("/api/upload/"):
            identifier = self.library.save(Path(route).stem, body, replace=False)
            path = self.library.find("songs", identifier)
            if not read_song(path)["notes"]:
                path.unlink()
                raise ValueError("this file has no notes")
            self.reply_json({"id": identifier})
            return
        request = json.loads(body)
        if not isinstance(request, dict):
            raise ValueError("bad request")
        if route == "/api/analyze":
            bank = self.banks.get(self.library.find("banks", request["bank"]))
            expression = default_expression()
            for name in ("vibrato", "portamento"):
                expression[name]["enabled"] = bool(request.get(name, True))
            self.reply_json(analyze_song(clean_song(request["song"]), bank, expression))
        elif route == "/api/save":
            data = ust_bytes(clean_song(request["song"]), str(request["name"]))
            self.reply_json({"id": self.library.save(request["name"], data, replace=True)})
        elif route == "/api/export":
            name = one_line(request["name"], 80) or "song"
            data = ust_bytes(clean_song(request["song"]), name, for_utau=True)
            self.reply(200, data, "application/octet-stream",
                       {"Content-Disposition": f"attachment; filename*=UTF-8''{quote(name)}.ust"})
        elif route == "/api/render":
            self.reply_json(self.start(request))
        elif route.startswith("/api/render/"):
            name, _, action = route.removeprefix("/api/render/").partition("/")
            if action == "cancel":
                self.renders.cancel(name)
            elif action == "delete":
                self.renders.delete(name)
            elif action == "marks":
                self.renders.set_marks(name, [
                    {"start_s": round(float(mark["start_s"]), 3), "text": one_line(mark.get("text", ""), 500)}
                    for mark in request["marks"][:1000]
                ])
            else:
                raise KeyError(action)
            self.reply_json({"ok": True})
        else:
            raise KeyError(route)

    def start(self, request: dict[str, object]) -> dict[str, object]:
        song = clean_song(request["song"])
        if not song["notes"]:
            raise ValueError("the song has no notes")
        bank = self.library.find("banks", request["bank"])
        known = [engine["id"] for engine in self.renders.engine_list()]
        engines = [name for name in known if name in request["engines"]]
        if not engines:
            raise ValueError("choose at least one version")
        span = request.get("range")
        if span is not None:
            span = [float(span[0]), float(span[1])]
            if not 0.0 <= span[0] < span[1]:
                raise ValueError("bad range")
        if request["master"] not in MASTERS or request["join"] not in ("smooth", "classic"):
            raise ValueError("bad option")
        options = {
            "bank_id": request["bank"], "engines": engines, "range": span, "master": request["master"],
            "join": request["join"], "dynamics": max(0.0, min(1.0, float(request["dynamics"]))),
            "vibrato": bool(request["vibrato"]), "portamento": bool(request["portamento"]),
        }
        return self.renders.add(song, one_line(request["name"], 80) or "song", bank, bank_name(bank), options)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--songs", type=Path, action="append", help="folder with .ust files (repeatable; default: data)")
    parser.add_argument("--voicebanks", type=Path, action="append", help="folder with voicebanks (repeatable; default: data)")
    parser.add_argument("--models", type=Path, action="append", default=[], help="folder with vocoder .onnx files (repeatable)")
    parser.add_argument("--lessampler", type=Path, default=ROOT / "build/max-gcc/bin/lessampler")
    parser.add_argument("--work", type=Path, default=ROOT / "build/lessutau", help="folder for edits, renders and caches")
    parser.add_argument("--port", type=int, default=8770)
    options = parser.parse_args()
    songs = [path.resolve() for path in options.songs or [ROOT / "data"]]
    banks = [path.resolve() for path in options.voicebanks or [ROOT / "data"]]
    for folder in (*songs, *banks, *options.models):
        if not folder.is_dir():
            parser.error(f"{folder} is not a folder")
    work = options.work.resolve()
    App.library = Library(songs, banks, work / "songs")
    App.renders = Renders(work, options.lessampler.resolve(), find_models(options.models))
    App.banks = Banks()
    server = ThreadingHTTPServer(("127.0.0.1", options.port), App)
    print(f"Open http://localhost:{options.port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
