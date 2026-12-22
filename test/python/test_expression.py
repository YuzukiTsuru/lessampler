#!/usr/bin/env python3
"""Unit tests for the host-side automatic expression helpers."""
from __future__ import annotations

import math
import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path
from unittest import mock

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


class SongPitchTest(unittest.TestCase):
    @staticmethod
    def song(*notes: tuple[int, float, float, dict[str, str]], auto: bool = True) -> pitch.SongPitch:
        settings = expression.default_expression()
        settings["portamento"]["enabled"] = auto
        settings["vibrato"]["enabled"] = auto
        timed = [ust.TimedNote(i, fields, "あ", midi, start, length) for i, (midi, start, length, fields) in enumerate(notes)]
        return pitch.SongPitch(timed, settings, [100.0] * len(timed))

    def test_curve_after_a_note_starts_at_its_pitch(self) -> None:
        for pbs in ("-25", "-25;0.0", "-25;30"):
            song = self.song((60, 0.0, 400.0, {}), (64, 400.0, 400.0, {"PBS": pbs, "PBW": "50", "PBY": "0"}))
            self.assertAlmostEqual(song.value(1, 300.0), 600.0)
            self.assertAlmostEqual(song.value(1, 375.0), 600.0)
            self.assertAlmostEqual(song.value(1, 400.0), 620.0)
            self.assertAlmostEqual(song.value(1, 425.0), 640.0)

    def test_curve_after_a_rest_uses_its_own_height(self) -> None:
        song = self.song((60, 0.0, 400.0, {}), (64, 900.0, 400.0, {"PBS": "-20;-15", "PBW": "40", "PBY": "0"}))
        self.assertAlmostEqual(song.value(1, 800.0), 625.0)
        self.assertAlmostEqual(song.value(1, 920.0), 640.0)
        self.assertAlmostEqual(song.value(0, 399.0), 600.0)

    def test_plain_note_after_a_rest_stays_on_pitch(self) -> None:
        song = self.song((60, 0.0, 400.0, {}), (64, 900.0, 400.0, {}))
        self.assertAlmostEqual(song.value(1, 800.0), 640.0)

    def test_both_sides_of_a_join_share_one_curve(self) -> None:
        song = self.song(
            (60, 0.0, 400.0, {"VBR": "80,150,40,0,0,0"}),
            (64, 400.0, 400.0, {"PBS": "-60", "PBW": "90", "PBY": "0"}),
            (62, 800.0, 400.0, {}),
        )
        for time_ms in range(250, 1150, 7):
            values = {round(song.value(index, float(time_ms)), 9) for index in range(3)}
            self.assertEqual(len(values), 1, time_ms)

    def test_late_curve_holds_the_previous_pitch(self) -> None:
        song = self.song((60, 0.0, 400.0, {}), (62, 400.0, 400.0, {"PBS": "50;-20", "PBW": "100"}))
        self.assertAlmostEqual(song.value(1, 440.0), 600.0)
        self.assertAlmostEqual(song.value(0, 440.0), 600.0)
        self.assertAlmostEqual(song.value(1, 550.0), 620.0)

    def test_start_without_width_does_not_hold_the_previous_pitch(self) -> None:
        song = self.song((60, 0.0, 400.0, {}), (64, 400.0, 400.0, {"PBS": "0"}))
        self.assertAlmostEqual(song.value(1, 500.0), 640.0)

    def test_shapes(self) -> None:
        def quarter(shape: str) -> float:
            fields = {"PBS": "0;0", "PBW": "100,100", "PBY": "10,10", "PBM": f"{shape},"}
            return self.song((60, 0.0, 400.0, fields)).value(0, 25.0) - 600.0

        self.assertAlmostEqual(quarter("s"), 2.5)
        self.assertAlmostEqual(quarter("r"), 10.0 * math.sin(math.pi / 8.0))
        self.assertAlmostEqual(quarter("j"), 10.0 * (1.0 - math.cos(math.pi / 8.0)))
        self.assertAlmostEqual(quarter(""), 5.0 * (1.0 - math.cos(math.pi / 4.0)))

    def test_automatic_glide(self) -> None:
        notes = ((60, 0.0, 400.0, {}), (64, 400.0, 400.0, {}))
        self.assertAlmostEqual(self.song(*notes).value(1, 365.0), 620.0)
        self.assertAlmostEqual(self.song(*notes).value(1, 325.0), 600.0)
        self.assertAlmostEqual(self.song(*notes, auto=False).value(1, 350.0), 620.0)

    def test_encoding(self) -> None:
        flat = self.song((60, 0.0, 400.0, {}))
        self.assertEqual(pitch.pitchbend_string(flat, 0, -100.0, 500.0, 44100, 120.0), "")
        bent = self.song((60, 0.0, 400.0, {"PBS": "0;-0.1", "PBW": "50", "PBY": "0"}))
        text = pitch.pitchbend_string(bent, 0, -100.0, 500.0, 44100, 120.0)
        self.assertTrue(text.startswith("//"))
        self.assertTrue(text.endswith("AA"))


class BreathTest(unittest.TestCase):
    def test_breath_lyric_detection(self) -> None:
        for lyric in ("息", "吸", "吐", "・", "breath", "?breath", "a R吐", "e R息F4"):
            self.assertTrue(breath.is_breath_lyric(lyric), lyric)
        for lyric in ("R", "あ", "a", ""):
            self.assertFalse(breath.is_breath_lyric(lyric), lyric)

    def test_breath_alias_from_lyric(self) -> None:
        self.assertEqual(breath.breath_alias("a R吐"), "a R吐")
        self.assertEqual(breath.breath_alias("e R息F4"), "e R息")
        self.assertEqual(breath.breath_alias("?i R吐A3"), "i R吐")
        self.assertIsNone(breath.breath_alias("・"))
        for lyric in ("x", "X", "?x"):
            self.assertTrue(breath.is_silence_lyric(lyric))
            self.assertFalse(breath.is_breath_lyric(lyric))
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


    def test_recorded_breath_skips_the_vowel(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            work = Path(temporary)
            sample = work / "breath.wav"
            with wave.open(str(sample), "wb") as handle:
                handle.setnchannels(1)
                handle.setsampwidth(2)
                handle.setframerate(44100)
                handle.writeframes(b"\x00\x00" * 44100)
            entry = OtoEntry(
                sample, "a R息", "a R息", offset=100.0, consonant=400.0, cutoff=-600.0, preutter=250.0, overlap=80.0
            )
            calls: list[list[str]] = []

            def run(command: list[str], **_: object) -> subprocess.CompletedProcess[str]:
                calls.append(command)
                Path(command[2]).write_bytes(b"")
                return subprocess.CompletedProcess(command, 0, "", "")

            with mock.patch.object(breath.subprocess, "run", run):
                segment = breath.make_breath_segment(
                    Path("lessampler"), work, "breath", entry, 44100, 0.0, 900.0, 60, 120.0, 30.0, 5,
                    plan.DEFAULT_ENVELOPE,
                )
            self.assertEqual(segment.length_ms, 350.0)
            self.assertEqual(calls[0][6], "350.000")
            self.assertEqual(calls[0][9], "-350.000")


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

    def test_breath_alias_follows_the_voice(self) -> None:
        sung = ust.TimedNote(0, {"VBR": "0"}, "a あ", 64, 0.0, 1000.0)
        written = ust.TimedNote(1, {"PBS": "-39;-70", "PBW": "33,75", "Intensity": "80"}, "a R吐", 71, 1000.0, 286.0)
        exhale = breath.follow_voice(written, sung)
        self.assertEqual(exhale.midi, 64)
        self.assertEqual(exhale.fields["Intensity"], "80")
        curve = pitch.SongPitch([sung, exhale])
        for time_ms in (900.0, 960.0, 1000.0, 1100.0, 1280.0):
            self.assertAlmostEqual(curve.value(1, time_ms), 640.0)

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
