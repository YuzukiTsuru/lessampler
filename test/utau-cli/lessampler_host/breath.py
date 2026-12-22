"""Breath segments: explicit breath lyrics, phrase gaps, and a noise fallback."""
from __future__ import annotations

import math
import random
import struct
import subprocess
import sys
import wave
from collections.abc import Sequence
from dataclasses import dataclass, replace
from pathlib import Path

from .oto import OtoEntry, closest_pitch_entry, probe_wav, select_entry, strip_pitch
from .placement import PlacedNote
from .plan import PlanNote
from .ust import TimedNote, midi_to_name

BREATH_ALIAS_TOKENS = ("R息", "R吐")
BREATH_LYRIC_TOKENS = {"breath", "息", "吸", "吐", "・"}
# UTAU songs cut the voice with a lyric that has no sample ("x.wav").
SILENCE_LYRIC_TOKENS = {"x"}
# A breath swells; the 5 ms attack of a note makes it start with a pop.
# The voice of the vowel rings on for a while after the preutterance.
VOICE_TAIL_MS = 60.0
# The resampler needs something left to stretch after the fixed part.
STRETCH_MARGIN_MS = 20.0
BREATH_ENVELOPE = "0,60,45,0,100,100,0"

_KANA_ROWS = (
    ("あいうえお", "aiueo"),
    ("かきくけこ", "aiueo"),
    ("がぎぐげご", "aiueo"),
    ("さしすせそ", "aiueo"),
    ("ざじずぜぞ", "aiueo"),
    ("たちつてと", "aiueo"),
    ("だぢづでど", "aiueo"),
    ("なにぬねの", "aiueo"),
    ("はひふへほ", "aiueo"),
    ("ばびぶべぼ", "aiueo"),
    ("ぱぴぷぺぽ", "aiueo"),
    ("まみむめも", "aiueo"),
    ("やゆよ", "auo"),
    ("らりるれろ", "aiueo"),
    ("わを", "ao"),
    ("ん", "n"),
    ("ぁぃぅぇぉ", "aiueo"),
    ("ゃゅょ", "auo"),
    ("ゔ", "u"),
    ("ゐ", "i"),
    ("ゑ", "e"),
)
KANA_VOWELS = {
    kana: vowel
    for row, vowels in _KANA_ROWS
    for kana, vowel in zip(row, vowels)
}


@dataclass(frozen=True)
class BreathSlot:
    """A free phrase gap. index is the placed note that follows it."""

    index: int
    start_ms: float
    duration_ms: float


def is_breath_lyric(lyric: str) -> bool:
    text = lyric.strip().lstrip("?")
    if text.lower() in BREATH_LYRIC_TOKENS:
        return True
    lower = text.lower()
    return any(token.lower() in lower for token in BREATH_ALIAS_TOKENS)


def is_silence_lyric(lyric: str) -> bool:
    return lyric.strip().lstrip("?").lower() in SILENCE_LYRIC_TOKENS


def follow_voice(breath: TimedNote, previous: TimedNote) -> TimedNote:
    """Let a breath alias such as "a R吐" carry on the note it breathes out of.

    Songs write breaths at any height. Taken literally, the end of the vowel
    slides there and changes to the samples of another register.
    """
    fields = {key: value for key, value in breath.fields.items() if key not in ("PBS", "PBW", "PBY", "PBM")}
    fields["VBR"] = "0"
    return replace(breath, midi=previous.midi, fields=fields)


def breath_alias(lyric: str) -> str | None:
    """Return an explicit alias such as "a R吐" from the lyric, if present."""
    text = lyric.strip().lstrip("?")
    lower = text.lower()
    if not any(token.lower() in lower for token in BREATH_ALIAS_TOKENS):
        return None
    return strip_pitch(text)[0].strip()


def breath_vowel(lyric: str) -> str | None:
    """Extract the vowel used by a voicebank's breath aliases."""
    text = lyric.strip().lstrip("?")
    if not text:
        return None
    token = text.split()[-1]
    for char in reversed(token):
        code = ord(char)
        if 0x30A1 <= code <= 0x30F6:
            char = chr(code - 0x60)
        if char in KANA_VOWELS:
            return KANA_VOWELS[char]
    lower = token.lower()
    for char in reversed(lower):
        if char in "aiueo":
            return char
    return "n" if lower.endswith("n") else None


def surrounding_lyric(notes: list[dict[str, str]], index: int) -> str | None:
    for direction in (1, -1):
        position = index + direction
        while 0 <= position < len(notes):
            lyric = notes[position].get("Lyric", "").strip()
            if lyric and lyric.upper() != "R" and not is_breath_lyric(lyric) and not is_silence_lyric(lyric):
                return lyric
            position += direction
    return None


def find_breath_entry(
    entries: list[OtoEntry],
    vowel: str | None,
    midi: int,
    prefix_map: dict[str, str],
    requested: str | None = None,
) -> OtoEntry | None:
    aliases: list[str] = []
    if requested:
        aliases.append(requested)
    if vowel:
        aliases.extend(f"{vowel} {token}" for token in BREATH_ALIAS_TOKENS)
    aliases.extend(BREATH_ALIAS_TOKENS)
    aliases.extend(("・", "breath"))
    for alias in aliases:
        entry = select_entry(entries, alias, midi, prefix_map)
        if entry is not None:
            return entry

    for token in (*BREATH_ALIAS_TOKENS, "・", "breath"):
        matches = [
            entry
            for entry in entries
            if token in entry.base or token in entry.alias
        ]
        if matches:
            return closest_pitch_entry(matches, midi)
    return None


def synthesize_breath(path: Path, sample_rate: int, duration_ms: float, seed: int,
                      peak: float) -> None:
    """Deterministic filtered-noise breath for voicebanks without a sample."""
    frames = max(1, int(round(duration_ms * 0.001 * sample_rate)))
    attack = max(1, int(round(0.025 * sample_rate)))
    release = max(1, int(round(0.060 * sample_rate)))
    rng = random.Random(seed)
    low_pass = 0.0
    slow = 0.0
    values: list[float] = []
    for index in range(frames):
        white = rng.uniform(-1.0, 1.0)
        low_pass += 0.25 * (white - low_pass)
        slow += 0.002 * (low_pass - slow)
        envelope = min(1.0, index / attack)
        envelope *= min(1.0, (frames - 1 - index) / release)
        values.append((low_pass - slow) * envelope)

    magnitude = max(abs(value) for value in values)
    if magnitude > 0.0:
        scale = peak / magnitude
        values = [value * scale for value in values]
    encoded = struct.pack(f"<{frames}h", *(max(-32768, min(32767, int(round(value * 32767.0)))) for value in values))
    with wave.open(str(path), "wb") as handle:
        handle.setnchannels(1)
        handle.setsampwidth(2)
        handle.setframerate(sample_rate)
        handle.writeframes(encoded)


def make_breath_segment(
    lessampler: Path,
    temporary: Path,
    name: str,
    entry: OtoEntry | None,
    sample_rate: int,
    position_ms: float,
    duration_ms: float,
    midi: int,
    tempo: float,
    volume_percent: float,
    seed: int,
    envelope: str,
) -> PlanNote | None:
    """Render one breath to a plan segment, using synthesis as a fallback."""
    duration_ms = max(0.0, duration_ms)
    if duration_ms < 20.0:
        return None
    volume_percent = max(0.0, min(100.0, volume_percent))
    source = None
    if entry is not None:
        probed = probe_wav(entry.wav)
        if probed is not None and probed[0] == sample_rate:
            # Breath aliases start inside a vowel and reach the breath at the
            # preutterance. A free-standing breath must not sing that vowel.
            wav_ms = probed[1] * 1000.0 / sample_rate
            offset_ms = entry.offset + max(0.0, entry.preutter) + VOICE_TAIL_MS
            end_ms = entry.offset - entry.cutoff if entry.cutoff < 0.0 else wav_ms - entry.cutoff
            available_ms = min(end_ms, wav_ms) - offset_ms
            if available_ms >= 2.0 * STRETCH_MARGIN_MS:
                duration_ms = min(duration_ms, available_ms - STRETCH_MARGIN_MS)
                source = entry

    if source is not None:
        output = temporary / f"{name}.wav"
        # Play the breath at its recorded speed; it is never stretched.
        fixed = duration_ms
        required = (math.floor(max(duration_ms, fixed) / 50.0 + 0.5) + 1.0) * 50.0
        command = [
            str(lessampler),
            str(source.wav),
            str(output),
            midi_to_name(midi),
            "100",
            "C0Y0G0",
            f"{offset_ms:.3f}",
            f"{required:.3f}",
            f"{fixed:.3f}",
            f"{-available_ms:.3f}",
            f"{volume_percent:.0f}",
            "0",
            f"!{tempo:g}",
            "",
        ]
        result = subprocess.run(command, capture_output=True, text=True)
        if result.returncode == 0 and output.is_file():
            return PlanNote(output, position_ms, duration_ms, envelope=envelope)
        message = result.stderr.strip() or result.stdout.strip()
        print(f"[warn] breath {name} failed: {message}; using synthesized noise", file=sys.stderr)

    output = temporary / f"{name}-synth.wav"
    synthesize_breath(output, sample_rate, duration_ms, seed, 0.5 * volume_percent / 100.0)
    return PlanNote(output, position_ms, duration_ms, envelope=envelope)


def auto_breath_slots(
    notes: Sequence[PlacedNote],
    breaths: Sequence[TimedNote],
    options: dict[str, object],
) -> list[BreathSlot]:
    """Plan one breath per phrase gap, skipping gaps with explicit breaths."""
    if not bool(options.get("enabled", True)):
        return []
    min_gap = float(options.get("min_gap_ms", 180.0))
    max_breath = float(options.get("max_ms", 600.0))
    slots: list[BreathSlot] = []
    previous_end = 0.0
    for index, note in enumerate(notes):
        gap_ms = note.start_ms - previous_end
        if gap_ms >= min_gap and not any(
            breath.end_ms > previous_end + 1e-4 and breath.start_ms < note.start_ms - 1e-4 for breath in breaths
        ):
            end_ms = note.start_ms - note.preutterance_ms - 20.0
            available = end_ms - (previous_end + 10.0)
            if available >= 60.0:
                duration_ms = min(gap_ms * 0.6, max_breath, available)
                slots.append(BreathSlot(index, end_ms - duration_ms, duration_ms))
        previous_end = note.end_ms
    return slots
