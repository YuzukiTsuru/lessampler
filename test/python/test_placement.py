#!/usr/bin/env python3
"""Unit tests for note placement, voicebank lookup, and plan output."""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "utau-cli"))

from lessampler_host.lyrics import fit_lyric, is_plain_song  # noqa: E402
from lessampler_host.oto import OtoEntry, parse_oto, select_entry  # noqa: E402
from lessampler_host.placement import MIN_JOIN_MS, note_timing, place_note, resolve_overlaps  # noqa: E402
from lessampler_host.plan import PlanNote, format_plan  # noqa: E402
from lessampler_host.render import phrase_start_envelope  # noqa: E402
from lessampler_host.ust import parse_ust, timed_notes  # noqa: E402

UST = """[#VERSION]
UST Version1.2
[#SETTING]
Tempo=120.00
[#0000]
Length=480
Lyric=a
NoteNum=60
[#0001]
Length=480
Lyric=a
NoteNum=62
[#0002]
Length=240
Lyric=R
NoteNum=60
[#0003]
Length=480
Lyric=a
NoteNum=64
[#TRACKEND]
"""


def placed_notes(overlap: float, preutter: float = 60.0):
    entry = OtoEntry(Path("a.wav"), "a", "a", offset=100.0, consonant=80.0, preutter=preutter, overlap=overlap)
    with tempfile.TemporaryDirectory() as temporary:
        path = Path(temporary) / "song.ust"
        path.write_text(UST, encoding="utf-8")
        tempo, _, notes = parse_ust(path)
    placed = [place_note(note, entry) for note in timed_notes(notes, tempo)]
    resolve_overlaps(placed)
    return placed


class PlacementTest(unittest.TestCase):
    def test_rests_only_advance_time(self) -> None:
        placed = placed_notes(30.0)
        self.assertEqual([note.start_ms for note in placed], [0.0, 500.0, 1250.0])
        self.assertEqual([note.note.index for note in placed], [0, 1, 3])

    def segment_overlap(self, overlap: float, smooth: bool) -> float:
        first, second, _ = placed_notes(overlap)
        timing = note_timing(first, second, smooth)
        self.assertGreaterEqual(timing.required_ms, timing.length_ms + timing.skip_ms)
        return timing.position_ms + timing.length_ms - note_timing(second, None).position_ms

    def test_segments_overlap_by_the_oto_overlap(self) -> None:
        for smooth in (False, True):
            self.assertAlmostEqual(self.segment_overlap(30.0, smooth), 30.0)

    def test_smooth_extends_short_overlaps_only(self) -> None:
        self.assertAlmostEqual(self.segment_overlap(5.0, False), 5.0)
        self.assertAlmostEqual(self.segment_overlap(5.0, True), MIN_JOIN_MS)
        self.assertAlmostEqual(self.segment_overlap(0.0, True), MIN_JOIN_MS)

    def test_deliberate_gap_is_kept(self) -> None:
        for smooth in (False, True):
            self.assertAlmostEqual(self.segment_overlap(-20.0, smooth), -20.0)

    def test_note_before_rest_is_not_extended(self) -> None:
        _, second, third = placed_notes(0.0)
        self.assertEqual(note_timing(second, third, True), note_timing(second, third, False))


class PhraseStartTest(unittest.TestCase):
    @staticmethod
    def envelope(overlap: float, **fields: str) -> str:
        entry = OtoEntry(Path("a.wav"), "a", "a", preutter=100.0, overlap=overlap)
        placed = place_note(next(timed_notes([{"Length": "480", "Lyric": "a", **fields}], 120.0)), entry)
        resolve_overlaps([placed])
        return phrase_start_envelope(placed)

    def test_fades_in_over_the_overlap(self) -> None:
        attacks = [self.envelope(value).split(",")[1] for value in (70.0, 0.0, -20.0, 300.0)]
        self.assertEqual(attacks, ["70", "5", "5", "100"])

    def test_only_the_stock_start_is_replaced(self) -> None:
        self.assertEqual(self.envelope(70.0, Envelope="0,5,44.4,0,90,100,0"), "0,70,44.4,0,90,100,0")
        self.assertEqual(self.envelope(70.0, Envelope="0,25,44.4,0,90,100,0"), "0,25,44.4,0,90,100,0")


class PlanTest(unittest.TestCase):
    def test_join_fields(self) -> None:
        notes = [PlanNote(Path("a.wav"), 0.0, 100.0), PlanNote(Path("b.wav"), 90.0, 100.0, connected=True)]
        text = format_plan(notes, Path("out.wav"), 44100, "none", "smooth")
        self.assertIn('join = "smooth"', text)
        self.assertEqual(text.count("connected = true"), 1)
        self.assertGreater(text.index("connected"), text.index("b.wav"))

    def test_dynamics_fields(self) -> None:
        notes = [PlanNote(Path("a.wav"), 0.0, 100.0, pitch=64), PlanNote(Path("breath.wav"), 90.0, 100.0)]
        text = format_plan(notes, Path("out.wav"), 44100, "none", "smooth", 0.5)
        self.assertIn("dynamics = 0.500", text)
        self.assertEqual(text.count("pitch = "), 1)
        self.assertLess(text.index("pitch = 64"), text.index("breath.wav"))


class OtoTest(unittest.TestCase):
    def test_parse_and_select_by_pitch_folder(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            bank = Path(temporary)
            for folder in ("A3", "A4"):
                (bank / folder).mkdir()
                (bank / folder / "oto.ini").write_text(f"a.wav=- a{folder},10,20,-30,40,5\n", encoding="utf-8")
                (bank / folder / "a.wav").touch()
            entries = parse_oto(bank)
        self.assertEqual(len(entries), 2)
        self.assertEqual((entries[0].offset, entries[0].cutoff, entries[0].overlap), (10.0, -30.0, 5.0))
        # A bare lyric matches the last part of a VCV alias.
        self.assertEqual(select_entry(entries, "a", 68, {}).folder, "A4")
        self.assertEqual(select_entry(entries, "- a", 58, {}).folder, "A3")
        self.assertIsNone(select_entry(entries, "ka", 60, {}))

    def test_empty_alias_takes_the_file_name(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            (Path(temporary) / "oto.ini").write_text("か.wav=,0,20,30,0,0\nき.wav=,0,20,30,0,0\n", encoding="utf-8")
            (Path(temporary) / "か.wav").touch()
            entries = parse_oto(Path(temporary))
        # The sample of "き" does not exist.
        self.assertEqual([entry.alias for entry in entries], ["か"])
        # A VCV score sings on a CV voicebank.
        self.assertIs(select_entry(entries, "a か", 60, {}), entries[0])

    def test_prefix_map_suffix_without_a_pitch(self) -> None:
        entries = [OtoEntry(Path("low.wav"), "か", "か"), OtoEntry(Path("high.wav"), "かF", "かF")]
        prefix_map = {"E5": "F"}
        self.assertEqual(select_entry(entries, "か", 76, prefix_map).alias, "かF")
        self.assertEqual(select_entry(entries, "か", 60, prefix_map).alias, "か")
        self.assertEqual(select_entry(entries, "?か", 76, prefix_map).alias, "か")


class TempoTest(unittest.TestCase):
    def test_tempo_changes_from_its_note_on(self) -> None:
        notes = [{"Length": "480", "Lyric": "a"} for _ in range(4)]
        notes[2]["Tempo"] = "240"
        self.assertEqual([note.start_ms for note in timed_notes(notes, 120.0)], [0.0, 500.0, 1000.0, 1250.0])


class LyricsTest(unittest.TestCase):
    ALIASES = {"- か", "a か", "a あ", "か", "ず"}

    def test_plain_song_takes_transitions(self) -> None:
        self.assertEqual(fit_lyric("か", None, self.ALIASES, True), "- か")
        self.assertEqual(fit_lyric("か", "な", self.ALIASES, True), "a か")
        self.assertEqual(fit_lyric("か", "の", self.ALIASES, True), "か")

    def test_written_transitions_are_kept(self) -> None:
        self.assertFalse(is_plain_song(["- か", "な"]))
        self.assertEqual(fit_lyric("か", "な", self.ALIASES, False), "か")
        self.assertEqual(fit_lyric("o か", "な", self.ALIASES, True), "o か")
        self.assertEqual(fit_lyric("a かA3", "な", self.ALIASES, False), "a か")
        self.assertEqual(fit_lyric("a かA3", "な", self.ALIASES | {"a かA3"}, False), "a かA3")

    def test_hold_and_same_sound(self) -> None:
        self.assertEqual(fit_lyric("-", "a か", self.ALIASES, True), "a あ")
        self.assertEqual(fit_lyric("-", None, self.ALIASES, True), "-")
        self.assertEqual(fit_lyric("づ", "つ", self.ALIASES, True), "ず")


if __name__ == "__main__":
    unittest.main()
