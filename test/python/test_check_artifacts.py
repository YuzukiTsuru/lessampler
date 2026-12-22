#!/usr/bin/env python3
"""The artifact check passes a clean song and finds planted faults."""
from __future__ import annotations

import sys
import tempfile
import unittest
import wave
from pathlib import Path

try:
    import numpy as np
except ImportError:
    np = None

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "quality"))

RATE = 44100


def tone(seconds: float, hertz: float = 220.0):
    time = np.arange(int(seconds * RATE)) / RATE
    return sum(0.2 / k * np.sin(2.0 * np.pi * hertz * k * time) for k in range(1, 30))


def write(path: Path, samples) -> None:
    with wave.open(str(path), "wb") as handle:
        handle.setnchannels(1)
        handle.setsampwidth(2)
        handle.setframerate(RATE)
        handle.writeframes((np.clip(samples, -1.0, 1.0) * 32767.0).astype("<i2").tobytes())


@unittest.skipIf(np is None, "numpy is not installed")
class CheckArtifactsTest(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        bank = self.root / "bank"
        bank.mkdir()
        write(bank / "a.wav", tone(3.0))
        (bank / "oto.ini").write_text("a.wav=a あ,500,150,-1500,100,40\n", encoding="cp932")
        # Four sung notes, a rest, four sung notes; 500 ms each.
        lyrics = ["a あ"] * 4 + ["R"] + ["a あ"] * 4
        notes = "".join(
            f"[#{i:04d}]\nLength=480\nLyric={lyric}\nNoteNum=57\nVBR=0\n" for i, lyric in enumerate(lyrics)
        )
        self.ust = self.root / "song.ust"
        self.ust.write_text(f"[#SETTING]\nTempo=120\n{notes}[#TRACKEND]\n", encoding="cp932")
        self.clean = tone(4.5)
        time = np.arange(len(self.clean)) / RATE
        self.clean *= np.clip(np.maximum((2.0 - time) / 0.035, (time - 2.4) / 0.040), 0.0, 1.0)

    def faults(self, samples) -> list[dict[str, object]]:
        import check_artifacts

        path = self.root / "render.wav"
        write(path, samples)
        return check_artifacts.check(path, self.ust, self.root / "bank")[0]

    def assert_found(self, samples, kind: str, time_s: float) -> None:
        found = self.faults(samples)
        self.assertTrue(
            any(f["kind"] == kind and f["start_s"] - 0.05 <= time_s <= f["end_s"] + 0.05 for f in found), found
        )

    def test_clean_song_passes(self) -> None:
        self.assertEqual(self.faults(self.clean), [])

    def test_planted_faults_are_found(self) -> None:
        def at(begin: float, end: float) -> slice:
            return slice(int(begin * RATE), int(end * RATE))

        noise = np.random.default_rng(1).uniform(-1.0, 1.0, len(self.clean))
        pop = self.clean.copy()
        pop[at(2.20, 2.23)] = 0.3 * noise[at(2.20, 2.23)]
        self.assert_found(pop, "pop", 2.20)
        hiss = self.clean.copy()
        hiss[at(1.2, 1.3)] += 0.3 * noise[at(1.2, 1.3)]
        self.assert_found(hiss, "extra", 1.25)
        pitch = self.clean.copy()
        pitch[at(1.0, 1.2)] = tone(4.5, 262.0)[at(1.0, 1.2)]
        self.assert_found(pitch, "pitch", 1.1)
        buzz = self.clean.copy()
        buzz[at(2.15, 2.3)] = 0.2 * tone(4.5)[at(2.15, 2.3)]
        self.assert_found(buzz, "buzz", 2.2)
        hole = self.clean.copy()
        hole[at(3.2, 3.3)] = 0.0
        self.assert_found(hole, "missing", 3.25)
        level = self.clean.copy()
        level[at(3.0, 3.5)] *= 0.35
        self.assert_found(level, "level", 3.2)


if __name__ == "__main__":
    unittest.main()
