#!/usr/bin/env python3
"""The review page lists renders, serves audio and keeps marks, for this computer only."""
from __future__ import annotations

import http.client
import json
import sys
import tempfile
import threading
import unittest
from http.server import ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "quality" / "review"))

import server  # noqa: E402

JSON = {"Content-Type": "application/json"}


class ReviewServerTest(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        (self.root / "song.wav").write_bytes(b"RIFF-audio")
        (self.root / "secret.txt").write_text("private", encoding="utf-8")
        fault = {"kind": "pop", "start_s": 1.0, "end_s": 1.1, "amount": 20.0, "unit": "dB", "lyric": "a"}
        (self.root / "song.check.json").write_text(json.dumps({"notes": [], "faults": [fault]}), encoding="utf-8")
        handler = type("Handler", (server.Review,), {"folder": self.root})
        self.http = ThreadingHTTPServer(("127.0.0.1", 0), handler)
        thread = threading.Thread(target=self.http.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(self.http.server_close)
        self.addCleanup(self.http.shutdown)

    def ask(self, method: str, path: str, body: str | None = None, headers: dict[str, str] | None = None):
        connection = http.client.HTTPConnection("127.0.0.1", self.http.server_port, timeout=5)
        self.addCleanup(connection.close)
        connection.request(method, path, body, headers or {})
        reply = connection.getresponse()
        return reply.status, reply.read()

    def test_page_render_and_audio(self) -> None:
        self.assertEqual(self.ask("GET", "/")[0], 200)
        self.assertEqual(json.loads(self.ask("GET", "/api/renders")[1]), [{"name": "song.wav", "marks": 0}])
        self.assertEqual(json.loads(self.ask("GET", "/api/render/song.wav")[1])["faults"][0]["kind"], "pop")
        self.assertEqual(self.ask("GET", "/audio/song.wav"), (200, b"RIFF-audio"))

    def test_marks_are_kept(self) -> None:
        mark = {"start_s": 2.0, "end_s": 2.5, "kind": "pop", "note": "here"}
        self.assertEqual(self.ask("POST", "/api/marks/song.wav", json.dumps([mark]), JSON)[0], 200)
        self.assertEqual(json.loads(self.ask("GET", "/api/render/song.wav")[1])["marks"], [mark])

    def test_nothing_else_is_reachable(self) -> None:
        for path in ("/audio/secret.txt", "/audio/..%2Fsecret.txt", "/secret.txt"):
            self.assertEqual(self.ask("GET", path)[0], 404)
        self.assertEqual(self.ask("GET", "/api/renders", headers={"Host": "example.com"})[0], 403)
        self.assertEqual(self.ask("POST", "/api/marks/other.wav", "[]", JSON)[0], 400)
        self.assertEqual(self.ask("POST", "/api/marks/song.wav", "[]", {"Content-Type": "text/plain"})[0], 400)


if __name__ == "__main__":
    unittest.main()
