"""Per-note pitch curves and the UTAU base-64 pitch bend encoding.

Curve values are tenths of a semitone, the UST unit.
"""
from __future__ import annotations

import math

from .expression import effective_vbr
from .ust import Vibrato, pitch_points

UTAU64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"


def fallback_pitch_points(start_ms: float,
                          previous_end: float,
                          glide_ms: float | None) -> list[tuple[float, float]]:
    """Hold the previous pitch, then glide into the note when auto is on."""
    default = [(start_ms, previous_end), (0.0, 0.0)]
    if glide_ms is None or previous_end == 0.0:
        return default
    glide_start = max(start_ms, -glide_ms)
    if glide_start <= start_ms:
        return default
    return [(start_ms, previous_end), (glide_start, previous_end), (0.0, 0.0)]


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


def pitch_value(points: list[tuple[float, float]], time_ms: float, fallback: float) -> float:
    if not points:
        return fallback
    if time_ms <= points[0][0]:
        return fallback
    if time_ms >= points[-1][0]:
        return points[-1][1]
    for index in range(len(points) - 1):
        left = points[index]
        right = points[index + 1]
        if time_ms <= right[0]:
            span = right[0] - left[0]
            if span <= 0.0:
                return right[1]
            fraction = (time_ms - left[0]) / span
            return left[1] + (right[1] - left[1]) * fraction
    return points[-1][1]


def pitchbend_string(
    note: dict[str, str],
    required_ms: float,
    fs: int,
    tempo: float,
    start_ms: float,
    previous_end: float,
    duration_ms: float,
    expression: dict[str, dict[str, object]] | None = None,
    portamento_ms: float | None = None,
) -> str:
    points = pitch_points(note)
    vbr = effective_vbr(note, duration_ms, expression)
    if not points:
        # The buffer head is the previous note's VCV vowel. Without a UST
        # pitch curve it must still carry the previous pitch until the note
        # start, otherwise the overlap pulls the previous note's tail to this
        # note's pitch.
        if vbr is None and (previous_end == 0.0 or start_ms >= 0.0):
            return ""
        points = fallback_pitch_points(start_ms, previous_end, portamento_ms)
    elif points[0][0] > 0.0:
        points = [(0.0, 0.0)] + points

    pitch_step = int(math.floor(60.0 / 96.0 / tempo * fs + 0.5))
    if pitch_step <= 0:
        return ""
    output_samples = int(required_ms * 0.001 * fs + 1.0)
    count = output_samples // pitch_step + 2
    step_ms = pitch_step * 1000.0 / fs

    encoded: list[str] = []
    for index in range(count):
        time_ms = start_ms + index * step_ms
        value = pitch_value(points, time_ms, previous_end)
        value += vibrato_cents(vbr, time_ms, duration_ms) / 10.0
        cents = max(-2048, min(2047, int(round(value * 10.0))))
        raw = cents & 0xFFF
        encoded.append(UTAU64[raw >> 6])
        encoded.append(UTAU64[raw & 63])
    return "".join(encoded)


def previous_pitch_context(
    note: dict[str, str],
    midi: int,
    previous_midi: int | None,
    previous_note: dict[str, str] | None,
    previous_duration: float,
) -> float:
    """Return the tenth-of-a-semitone value to hold before this note's curve."""
    if previous_midi is None or previous_note is None:
        points = pitch_points(note)
        return points[0][1] if points else 0.0

    previous_points = pitch_points(previous_note)
    if previous_points:
        previous_value = pitch_value(previous_points, previous_duration, previous_points[0][1])
    else:
        previous_value = 0.0
    return previous_value + (previous_midi - midi) * 10.0
