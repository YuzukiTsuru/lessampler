#!/usr/bin/env python3
"""Unit tests for the host-side automatic expression helpers."""
from __future__ import annotations

import sys
import tempfile
import unittest
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "utau-cli"))

from lessampler_host import breath, expression, pitch, plan, ust  # noqa: E402
from lessampler_host.oto import OtoEntry  # noqa: E402
from lessampler_host.placement import PlacedNote  # noqa: E402


class EffectiveVbrTest(unittest.TestCase):
    def test_explicit_vbr_wins(self) -> None:
        note = {"VBR": "20,100,30,10,10,0"}
        self.assertEqual(expression.effective_vbr(note, 1000.0), ust.parse_vbr(note))

    def test_zero_vbr_blocks_auto_vibrato(self) -> None:
        self.assertIsNone(expression.effective_vbr({"VBR": "0,100,0"}, 1000.0))

    def test_long_plain_note_gets_vibrato(self) -> None:
        vbr = expression.effective_vbr({}, 1000.0, expression.default_expression())
        self.assertIsNotNone(vbr)
        length, period, depth, fade_in, fade_out, phase = vbr
        self.assertAlmostEqual(length, 82.0)
        self.assertAlmostEqual(period, 1000.0 / 5.4)
        self.assertAlmostEqual(depth, 28.0)
        self.assertAlmostEqual(fade_in, 100.0 * 200.0 / 820.0)
        self.assertEqual(fade_out, 0.0)
        self.assertEqual(phase, 0.0)

    def test_short_note_stays_plain(self) -> None:
        self.assertIsNone(expression.effective_vbr({}, 500.0))

    def test_explicit_pitch_curve_blocks_auto_vibrato(self) -> None:
        self.assertIsNone(expression.effective_vbr({"PBS": "0,0"}, 1000.0))
        self.assertIsNone(expression.effective_vbr({"PBY": "10"}, 1000.0))

    def test_disabled_vibrato(self) -> None:
        settings = expression.default_expression()
        settings["vibrato"]["enabled"] = False
        self.assertIsNone(expression.effective_vbr({}, 1000.0, settings))


class PortamentoTest(unittest.TestCase):
    def test_adjacent_plain_note_gets_glide(self) -> None:
        glide = expression.auto_portamento_glide({}, 60, 64, 50.0, 1000.0, expression.default_expression()["portamento"])
        self.assertEqual(glide, 70.0)

    def test_large_gap_or_interval_is_ignored(self) -> None:
        options = expression.default_expression()["portamento"]
        self.assertIsNone(expression.auto_portamento_glide({}, 60, 64, 500.0, 1000.0, options))
        self.assertIsNone(expression.auto_portamento_glide({}, 60, 73, 50.0, 1000.0, options))

    def test_explicit_curve_or_short_note_is_ignored(self) -> None:
        options = expression.default_expression()["portamento"]
        self.assertIsNone(expression.auto_portamento_glide({"PBS": "0,0"}, 60, 64, 50.0, 1000.0, options))
        self.assertIsNone(expression.auto_portamento_glide({}, 60, 64, 50.0, 50.0, options))

    def test_disabled_portamento(self) -> None:
        settings = expression.default_expression()
        settings["portamento"]["enabled"] = False
        self.assertIsNone(
            expression.auto_portamento_glide({}, 60, 64, 50.0, 1000.0, settings["portamento"])
        )

    def test_fallback_points_hold_then_glide(self) -> None:
        self.assertEqual(
            pitch.fallback_pitch_points(-200.0, 40.0, 70.0),
            [(-200.0, 40.0), (-70.0, 40.0), (0.0, 0.0)],
        )
        self.assertEqual(
            pitch.fallback_pitch_points(-200.0, 40.0, None),
            [(-200.0, 40.0), (0.0, 0.0)],
        )
        self.assertEqual(
            pitch.fallback_pitch_points(-200.0, 0.0, 70.0),
            [(-200.0, 0.0), (0.0, 0.0)],
        )


class BreathTest(unittest.TestCase):
    def test_breath_lyric_detection(self) -> None:
        for lyric in ("x", "X", "息", "吸", "吐", "・", "breath", "?x", "a R吐", "e R息F4"):
            self.assertTrue(breath.is_breath_lyric(lyric), lyric)
        for lyric in ("R", "あ", "a", ""):
            self.assertFalse(breath.is_breath_lyric(lyric), lyric)

    def test_breath_alias_from_lyric(self) -> None:
        self.assertEqual(breath.breath_alias("a R吐"), "a R吐")
        self.assertEqual(breath.breath_alias("e R息F4"), "e R息")
        self.assertEqual(breath.breath_alias("?i R吐A3"), "i R吐")
        self.assertIsNone(breath.breath_alias("x"))
        self.assertIsNone(breath.breath_alias("あ"))

    def test_breath_vowel(self) -> None:
        self.assertEqual(breath.breath_vowel("あ"), "a")
        self.assertEqual(breath.breath_vowel("か"), "a")
        self.assertEqual(breath.breath_vowel("し"), "i")
        self.assertEqual(breath.breath_vowel("ん"), "n")
        self.assertEqual(breath.breath_vowel("ア"), "a")
        self.assertEqual(breath.breath_vowel("ka"), "a")
        self.assertEqual(breath.breath_vowel("a あ"), "a")
        self.assertIsNone(breath.breath_vowel(""))

    def test_surrounding_lyric_skips_breath_and_rest(self) -> None:
        notes = [
            {"Lyric": "あ"},
            {"Lyric": "x"},
            {"Lyric": "R"},
            {"Lyric": "a R吐"},
            {"Lyric": "い"},
        ]
        self.assertEqual(breath.surrounding_lyric(notes, 1), "い")
        self.assertEqual(breath.surrounding_lyric([{"Lyric": "あ"}, {"Lyric": "x"}], 1), "あ")

    def test_breath_entry_prefers_matching_vowel(self) -> None:
        def entry(base: str, pitch: int | None) -> OtoEntry:
            return OtoEntry(Path("sample.wav"), f"{base}A3", base, "A3", "A3", pitch)

        entries = [
            entry("a R息", 57),
            entry("i R息", 57),
            entry("a R吐", 57),
        ]
        selected = breath.find_breath_entry(entries, "a", 60, {})
        self.assertIsNotNone(selected)
        self.assertEqual(selected.base, "a R息")
        self.assertEqual(breath.find_breath_entry(entries, None, 60, {}).base, "a R息")
        requested = breath.find_breath_entry(entries, None, 60, {}, "a R吐")
        self.assertIsNotNone(requested)
        self.assertEqual(requested.base, "a R吐")

    def test_synth_breath_is_deterministic_and_bounded(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            first = Path(temporary) / "first.wav"
            second = Path(temporary) / "second.wav"
            breath.synthesize_breath(first, 44100, 300.0, 7, 0.15)
            breath.synthesize_breath(second, 44100, 300.0, 7, 0.15)
            self.assertEqual(first.read_bytes(), second.read_bytes())
            with wave.open(str(first), "rb") as handle:
                self.assertEqual(handle.getframerate(), 44100)
                self.assertEqual(handle.getnchannels(), 1)
                self.assertEqual(handle.getsampwidth(), 2)
                self.assertEqual(handle.getnframes(), 13230)

    def test_synth_breath_segment_fallback(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            work = Path(temporary)
            segment = breath.make_breath_segment(
                Path("lessampler"),
                work,
                "breath-test",
                None,
                44100,
                100.0,
                250.0,
                60,
                120.0,
                30.0,
                3,
                plan.DEFAULT_ENVELOPE,
            )
            self.assertIsNotNone(segment)
            self.assertTrue(Path(str(segment.input)).is_file())
            self.assertEqual(segment.position_ms, 100.0)
            self.assertEqual(segment.length_ms, 250.0)

    def test_mismatched_sample_rate_falls_back_to_synth(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            work = Path(temporary)
            sample = work / "breath.wav"
            with wave.open(str(sample), "wb") as handle:
                handle.setnchannels(1)
                handle.setsampwidth(2)
                handle.setframerate(22050)
                handle.writeframes(b"\x00\x00" * 2205)
            entry = OtoEntry(sample, "R息", "R息")
            segment = breath.make_breath_segment(
                Path("lessampler"),
                work,
                "breath-mismatch",
                entry,
                44100,
                0.0,
                200.0,
                60,
                120.0,
                30.0,
                4,
                plan.DEFAULT_ENVELOPE,
            )
            self.assertIsNotNone(segment)
            self.assertTrue(str(segment.input).endswith("-synth.wav"))


class AutoBreathSlotTest(unittest.TestCase):
    @staticmethod
    def note(start: float, duration: float) -> PlacedNote:
        timed = ust.TimedNote(0, {}, "あ", 60, start, duration)
        placed = PlacedNote(timed, OtoEntry(Path("a.wav"), "あ", "あ"))
        placed.preutterance_ms = 100.0
        return placed

    def test_phrase_gap_gets_one_breath(self) -> None:
        notes = [self.note(0.0, 1000.0), self.note(1500.0, 1000.0)]
        slots = breath.auto_breath_slots(notes, [], expression.default_expression()["breath"])
        self.assertEqual(len(slots), 1)
        self.assertEqual(slots[0].index, 1)
        self.assertAlmostEqual(slots[0].duration_ms, 300.0)
        self.assertAlmostEqual(slots[0].start_ms, 1080.0)

    def test_small_gap_is_ignored(self) -> None:
        notes = [self.note(0.0, 1000.0), self.note(1100.0, 1000.0)]
        self.assertEqual(breath.auto_breath_slots(notes, [], expression.default_expression()["breath"]), [])

    def test_explicit_breath_suppresses_auto(self) -> None:
        notes = [self.note(0.0, 1000.0), self.note(1500.0, 1000.0)]
        events = [ust.TimedNote(0, {}, "x", 60, 1200.0, 200.0)]
        self.assertEqual(breath.auto_breath_slots(notes, events, expression.default_expression()["breath"]), [])

    def test_disabled_breath(self) -> None:
        notes = [self.note(0.0, 1000.0), self.note(1500.0, 1000.0)]
        options = expression.default_expression()["breath"]
        options["enabled"] = False
        self.assertEqual(breath.auto_breath_slots(notes, [], options), [])


class ExpressionFileTest(unittest.TestCase):
    def test_toml_overrides_defaults(self) -> None:
        if expression.tomllib is None:
            self.skipTest("tomllib requires Python 3.11+")
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "expression.toml"
            path.write_text(
                "[vibrato]\nrate_hz = 6.0\ndepth_cents = 20\nenabled = false\n"
                "[breath]\nlevel = 0.45\n",
                encoding="utf-8",
            )
            settings = expression.load_expression(path)
        self.assertFalse(settings["vibrato"]["enabled"])
        self.assertEqual(settings["vibrato"]["rate_hz"], 6.0)
        self.assertEqual(settings["vibrato"]["depth_cents"], 20.0)
        self.assertEqual(settings["breath"]["level"], 0.45)
        self.assertEqual(settings["portamento"]["glide_ms"], 70.0)

    def test_invalid_file_is_reported(self) -> None:
        if expression.tomllib is None:
            self.skipTest("tomllib requires Python 3.11+")
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "expression.toml"
            path.write_text("[vibrato\n", encoding="utf-8")
            with self.assertRaises(SystemExit):
                expression.load_expression(path)


if __name__ == "__main__":
    unittest.main()
