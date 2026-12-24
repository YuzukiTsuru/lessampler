#!/usr/bin/env python3
"""lessutau keeps songs intact, renders in a queue, and answers this computer only."""
from __future__ import annotations

import http.client
import json
import stat
import sys
import tempfile
import threading
import time
import unittest
import wave
from http.server import ThreadingHTTPServer
from pathlib import Path
from urllib.parse import quote

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "lessutau"))

import jobs  # noqa: E402
import server  # noqa: E402
import song as songs  # noqa: E402

JSON = {"Content-Type": "application/json"}
UST = """[#SETTING]
Tempo=130.00238337702856
Flags=B50
[#0000]
Length=480
Lyric=R
NoteNum=60
[#0001]
Length=480
Lyric=あ
NoteNum=60
PBS=-40;0
PBW=80
[#0002]
Length=240
Lyric=い
NoteNum=64
Tempo=90
Velocity=120
[#TRACKEND]
"""
# Stands in for the binary: writes half a second of silence wherever an output is named.
FAKE = f"""#!{sys.executable}
import sys, tomllib, wave
a = sys.argv
if a[1] == "--plan":
    target = tomllib.load(open(a[2], "rb"))["output"]
elif a[1] == "--polish":
    print("no model"); sys.exit(3)
elif a[1] == "--f0":
    open(a[3], "w").write("time_ms,f0_hz\\n0,220\\n5,0\\n"); sys.exit()
else:
    open(__file__ + ".calls", "a").write(a[3] + "\\n")
    target = a[2]
with wave.open(target, "wb") as w:
    w.setparams((1, 2, 44100, 0, "NONE", "")); w.writeframes(bytes(44100))
"""


class LessutauTest(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        data = self.root / "data"
        bank = data / "bank"
        bank.mkdir(parents=True)
        (bank / "character.txt").write_text("name=テスト", encoding="utf-8")
        (bank / "oto.ini").write_text("a.wav=あ,0,50,-400,30,10\na.wav=い,0,50,-400,30,10\n", encoding="utf-8")
        with wave.open(str(bank / "a.wav"), "wb") as sample:
            sample.setparams((1, 2, 44100, 0, "NONE", ""))
            sample.writeframes(bytes(44100))
        self.ust = data / "song.ust"
        self.ust.write_text(UST, encoding="cp932")
        self.binary = self.root / "lessampler"
        self.binary.write_text(FAKE, encoding="utf-8")
        self.binary.chmod(self.binary.stat().st_mode | stat.S_IXUSR)
        model = self.root / "nhv_v3.onnx"
        model.write_bytes(b"")
        page = self.root / "page"
        page.mkdir()
        (page / "index.html").write_text("<p>page</p>", encoding="utf-8")
        work = self.root / "work"
        self.renders = jobs.Renders(work, self.binary, jobs.find_models([self.root]))
        self.library = server.Library([data], [data], work / "songs")
        handler = type("Handler", (server.App,), {
            "library": self.library, "renders": self.renders, "banks": songs.Banks(), "page": page,
        })
        self.http = ThreadingHTTPServer(("127.0.0.1", 0), handler)
        threading.Thread(target=self.http.serve_forever, daemon=True).start()
        self.addCleanup(self.http.server_close)
        self.addCleanup(self.http.shutdown)

    def ask(self, method: str, path: str, body: object = None, headers: dict[str, str] | None = None):
        connection = http.client.HTTPConnection("127.0.0.1", self.http.server_port, timeout=20)
        self.addCleanup(connection.close)
        data = body if isinstance(body, bytes) or body is None else json.dumps(body)
        connection.request(method, path, data, headers or (JSON if method == "POST" else {}))
        reply = connection.getresponse()
        return reply.status, reply.read()

    def song(self) -> dict[str, object]:
        song = json.loads(self.ask("GET", "/api/song/" + quote("data/song.ust", safe=""))[1])
        for number, note in enumerate(song["notes"]):
            note["id"] = f"n{number}"
        return song

    def render(self, **options: object) -> dict[str, object]:
        request = {"song": self.song(), "bank": "data/bank", "name": "song", "engines": ["world"], "range": None,
                   "master": "warm", "join": "smooth", "dynamics": 1, "vibrato": True, "portamento": True, **options}
        status, reply = self.ask("POST", "/api/render", request)
        self.assertEqual(status, 200, reply)
        name = json.loads(reply)["id"]
        for _ in range(400):
            job = next(job for job in json.loads(self.ask("GET", "/api/renders")[1]) if job["id"] == name)
            if job["state"] not in ("queued", "running"):
                return job
            time.sleep(0.05)
        self.fail("the render did not end")

    def test_song_survives_a_round_trip(self) -> None:
        song = self.song()
        self.assertEqual([(note["tick"], note["lyric"]) for note in song["notes"]], [(480, "あ"), (960, "い")])
        self.assertEqual(song["tempos"][1], {"tick": 960, "bpm": 90.0})
        for for_utau in (False, True):
            path = self.root / "copy.ust"
            path.write_bytes(songs.ust_bytes(songs.clean_song(song), "copy", for_utau))
            copy = songs.read_song(path)
            for note in song["notes"]:
                note.pop("id", None)
            self.assertEqual(copy, song)
            song = self.song()

    def test_fields_cannot_add_lines(self) -> None:
        song = self.song()
        song["notes"][0]["lyric"] = "あ\n[#9999]"
        song["notes"][0]["fields"] = {"Flags": "a\r\nLyric=x", "Bad=Name": "1", "Length": "9"}
        text = songs.ust_bytes(songs.clean_song(song), "x").decode()
        self.assertNotIn("\n[#9999]", text)
        self.assertNotIn("Bad", text)
        self.assertEqual(text.count("Lyric="), 4)
        self.assertNotIn("\nLyric=x", text)

    def test_analysis(self) -> None:
        song = self.song()
        song["notes"].append({"id": "gone", "tick": 1200, "length": 480, "midi": 60, "lyric": "zz", "fields": {}})
        status, reply = self.ask("POST", "/api/analyze", {"song": song, "bank": "data/bank"})
        self.assertEqual(status, 200, reply)
        result = json.loads(reply)
        self.assertEqual(result["missing"], ["gone"])
        self.assertEqual(result["notes"]["n0"]["alias"], "あ")
        self.assertAlmostEqual(result["notes"]["n1"]["pitch"][-1], 64.0)

    def test_render_reuses_notes(self) -> None:
        job = self.render()
        self.assertEqual((job["state"], job["error"]), ("done", ""))
        self.assertTrue(job["versions"][0]["f0"])
        self.assertEqual(self.ask("GET", f"/api/render/{job['id']}/world.wav")[1][:4], b"RIFF")
        song = self.song()
        song["notes"][1]["fields"]["Intensity"] = "50"
        self.render(song=song)
        calls = (self.renders.engines / "world/lessampler.calls").read_text().split()
        self.assertEqual(len(calls), 3)  # Two notes, then only the edited one.

    def test_failures_are_told(self) -> None:
        job = self.render(engines=["nhv"])
        self.assertEqual((job["state"], job["error"]), ("failed", "no model"))
        job = self.render(range=[100, 200])
        self.assertEqual(job["state"], "failed")
        self.assertIn("no sound", job["error"])

    def test_originals_are_kept(self) -> None:
        before = self.ust.read_bytes()
        status, reply = self.ask("POST", "/api/save", {"song": self.song(), "name": "../../data/song"})
        self.assertEqual(status, 200, reply)
        self.assertEqual(self.ust.read_bytes(), before)
        self.assertEqual([path.parent for path in self.library.songs.values()], [self.library.saved, self.ust.parent])
        octets = {"Content-Type": "application/octet-stream"}
        self.assertEqual(self.ask("POST", "/api/upload/new.ust", before, octets)[0], 200)
        self.assertEqual(self.ask("POST", "/api/upload/bad.ust", b"nothing", octets)[0], 400)

    def test_nothing_else_is_reachable(self) -> None:
        for path in ("/..%2Fnhv_v3.onnx", "/api/song/..%2Fsecret", "/api/render/x/job.json"):
            self.assertIn(self.ask("GET", path)[0], (400, 404))
        self.assertEqual(self.ask("GET", "/"), (200, b"<p>page</p>"))
        self.assertEqual(self.ask("GET", "/", headers={"Host": "example.com"})[0], 403)
        self.assertEqual(self.ask("POST", "/api/render", b"{}", {"Content-Type": "text/plain"})[0], 400)
        self.assertEqual(self.ask("POST", "/api/render", {"song": 1})[0], 400)


if __name__ == "__main__":
    unittest.main()
