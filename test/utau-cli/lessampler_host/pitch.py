"""Per-note pitch curves and the UTAU base-64 pitch bend encoding.

Curve values are tenths of a semitone, the UST unit.
"""
from __future__ import annotations

import math
from collections.abc import Sequence
from dataclasses import dataclass

from .expression import auto_portamento_glide, default_expression, effective_vbr
from .ust import ADJACENT_MS, TimedNote, Vibrato, pitch_points, pitch_shapes

UTAU64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"


def vibrato_cents(vbr: Vibrato | None,
                  time_ms: float, duration_ms: float) -> float:
    if vbr is None or duration_ms <= 0.0 or time_ms <= 0.0 or time_ms > duration_ms:
        return 0.0
    length, period, depth, fade_in, fade_out, phase = vbr
    vibrato_ms = duration_ms * length / 100.0
    if vibrato_ms <= 0.0 or time_ms < duration_ms - vibrato_ms:
        return 0.0
    position = (time_ms - (duration_ms - vibrato_ms)) / vibrato_ms
    gain = 1.0
    fade_in_fraction = fade_in / 100.0
    fade_out_fraction = fade_out / 100.0
    if fade_in_fraction > 0.0 and position < fade_in_fraction:
        gain *= position / fade_in_fraction
    if fade_out_fraction > 0.0 and position > 1.0 - fade_out_fraction:
        gain *= (1.0 - position) / fade_out_fraction
    gain = max(0.0, min(1.0, gain))
    angle = 2.0 * math.pi * ((time_ms - (duration_ms - vibrato_ms)) / period + phase / 100.0)
    return depth * gain * math.sin(angle)


def shaped(fraction: float, shape: str) -> float:
    """Progress along one curve segment for a PBM shape."""
    if shape == "s":
        return fraction
    if shape == "r":
        return math.sin(0.5 * math.pi * fraction)
    if shape == "j":
        return 1.0 - math.cos(0.5 * math.pi * fraction)
    return 0.5 * (1.0 - math.cos(math.pi * fraction))


@dataclass(frozen=True)
class NoteCurve:
    """One note's pitch curve in song time and absolute tenths of a semitone."""

    note: TimedNote
    # Sung directly after the previous note, or gliding from it.
    connected: bool
    points: list[tuple[float, float]]
    shapes: list[str]
    vibrato: Vibrato | None

    @property
    def start_ms(self) -> float:
        return self.points[0][0]

    def value(self, time_ms: float) -> float:
        """The curve without vibrato, held flat outside its points."""
        if time_ms < self.points[0][0]:
            return self.points[0][1]
        for left, right, shape in zip(self.points, self.points[1:], self.shapes):
            if time_ms < right[0]:
                fraction = (time_ms - left[0]) / (right[0] - left[0])
                return left[1] + (right[1] - left[1]) * shaped(fraction, shape)
        return self.points[-1][1]

    def vibrato_value(self, time_ms: float) -> float:
        return vibrato_cents(self.vibrato, time_ms - self.note.start_ms, self.note.duration_ms) / 10.0


class SongPitch:
    """The pitch of a whole song.

    Neighbouring notes are rendered separately but sound together while they
    crossfade, so both must read the same curve there. As in UTAU, a curve that
    follows a sung note starts at that note's pitch whatever PBS says; the PBS
    height only counts after a rest.
    """

    def __init__(
        self,
        notes: Sequence[TimedNote],
        expression: dict[str, dict[str, object]] | None = None,
        preutterances: Sequence[float] | None = None,
    ) -> None:
        options = expression if expression is not None else default_expression()
        self.curves: list[NoteCurve] = []
        for index, note in enumerate(notes):
            previous = self.curves[-1] if self.curves else None
            preutterance = preutterances[index] if preutterances is not None else 0.0
            self.curves.append(self._curve(note, previous, options, preutterance))

    @staticmethod
    def _curve(
        note: TimedNote,
        previous: NoteCurve | None,
        options: dict[str, dict[str, object]],
        preutterance_ms: float,
    ) -> NoteCurve:
        base = note.midi * 10.0
        gap_ms = note.start_ms - previous.note.end_ms if previous is not None else math.inf
        connected = gap_ms <= ADJACENT_MS
        own = pitch_points(note.fields)
        if own:
            points = [(note.start_ms + x, base + y) for x, y in own]
            if connected and len(points) == 1:
                points.append((points[0][0], base))
        else:
            glide = None
            if previous is not None:
                glide = auto_portamento_glide(
                    note.fields, previous.note.midi, note.midi, gap_ms, note.duration_ms, options["portamento"]
                )
            if glide is not None:
                connected = True
            elif connected:
                glide = preutterance_ms
            points = [(note.start_ms, base)]
            if glide:
                points.insert(0, (note.start_ms - glide, base))
        if connected and previous is not None and len(points) > 1:
            points[0] = (points[0][0], previous.value(points[0][0]))
        return NoteCurve(
            note,
            connected,
            points,
            pitch_shapes(note.fields, len(points) - 1),
            effective_vbr(note.fields, note.duration_ms, options),
        )

    def value(self, index: int, time_ms: float) -> float:
        """Tenths of a semitone above MIDI 0 while note index sounds."""
        curves = self.curves
        owner = index
        while owner > 0 and curves[owner].connected and time_ms < curves[owner].start_ms:
            owner -= 1
        if owner == index:
            while owner + 1 < len(curves) and curves[owner + 1].connected and time_ms >= curves[owner + 1].start_ms:
                owner += 1
        value = curves[owner].value(time_ms)

        # Vibrato belongs to the time span of its own note.
        singer = index
        while singer > 0 and curves[singer].connected and time_ms <= curves[singer].note.start_ms:
            singer -= 1
        while (
            singer + 1 < len(curves) and curves[singer + 1].connected and time_ms > curves[singer + 1].note.start_ms
        ):
            singer += 1
        return value + curves[singer].vibrato_value(time_ms)


def pitchbend_string(
    pitch: SongPitch, index: int, start_ms: float, required_ms: float, sample_rate: int, tempo: float
) -> str:
    """Encode the curve for a buffer of note index that starts at song time start_ms."""
    pitch_step = int(math.floor(60.0 / 96.0 / tempo * sample_rate + 0.5))
    if pitch_step <= 0:
        return ""
    output_samples = int(required_ms * 0.001 * sample_rate + 1.0)
    count = output_samples // pitch_step + 2
    step_ms = pitch_step * 1000.0 / sample_rate
    base = pitch.curves[index].note.midi * 10.0

    cents = [
        max(-2048, min(2047, round((pitch.value(index, start_ms + step * step_ms) - base) * 10.0)))
        for step in range(count)
    ]
    if not any(cents):
        return ""
    return "".join(UTAU64[(value & 0xFFF) >> 6] + UTAU64[value & 63] for value in cents)
