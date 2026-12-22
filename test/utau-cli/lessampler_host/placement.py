"""UTAU placement: effective preutterance and overlap, and resampler timing."""
from __future__ import annotations

import math
from collections.abc import Sequence
from dataclasses import dataclass, field

from .oto import OtoEntry
from .ust import ADJACENT_MS, TimedNote, optional_float, parse_float

# Some oto entries have a fixed/consonant part longer than the short note
# that uses them. Without a cap the wavtool segment ends inside the consonant
# and the vowel never sounds. Keep at least this much vowel in the segment.
MIN_VOWEL_MS = 30.0
# Aliases that end the voice: breaths and releases into silence.
VOICE_END_TOKENS = ("R息", "R吐", " R")

# Shortest crossfade of a smooth join. Shorter overlaps would click or leave a
# dip, so the outgoing note is held a little longer.
MIN_JOIN_MS = 15.0


@dataclass
class PlacedNote:
    """A note with its voicebank entry. Times are milliseconds."""

    note: TimedNote
    entry: OtoEntry
    velocity: int = 100
    # Start and duration at the precision written to the plan.
    start_ms: float = field(init=False)
    duration_ms: float = field(init=False)
    preutterance_ms: float = 0.0
    overlap_ms: float = 0.0

    def __post_init__(self) -> None:
        self.start_ms = round(self.note.start_ms, 6)
        self.duration_ms = round(self.note.duration_ms, 6)

    @property
    def end_ms(self) -> float:
        return self.start_ms + self.duration_ms

    @property
    def consonant_rate(self) -> float:
        """Duration factor of the consonant: 2^(1 - velocity / 100)."""
        return 2.0 ** (1.0 - self.velocity / 100.0)


@dataclass(frozen=True)
class NoteTiming:
    """Resampler arguments and wavtool segment of one placed note."""

    position_ms: float
    length_ms: float
    skip_ms: float
    offset_ms: float
    required_ms: float
    fixed_ms: float
    cutoff_ms: float
    # The consonant length before it was capped to keep some vowel.
    fixed_requested_ms: float


def place_note(note: TimedNote, entry: OtoEntry) -> PlacedNote:
    velocity = round(max(0.0, min(200.0, parse_float(note.fields.get("Velocity", "100"), 100.0))))
    return PlacedNote(note, entry, int(velocity))


def is_adjacent(note: PlacedNote, following: PlacedNote | None) -> bool:
    return following is not None and following.start_ms <= note.end_ms + ADJACENT_MS


def resolve_overlaps(notes: Sequence[PlacedNote]) -> None:
    """Fill in the effective preutterance and overlap of every note.

    The oto values are scaled by the consonant velocity and shortened when the
    previous note is too short (UTAU's ACPT rule). UST overrides win.
    """
    previous: PlacedNote | None = None
    for note in notes:
        preutterance = note.entry.preutter * note.consonant_rate
        overlap = note.entry.overlap * note.consonant_rate
        if previous is not None:
            limit = preutterance
            gap = note.start_ms - previous.end_ms
            if gap <= ADJACENT_MS:
                if overlap > 0.0 and preutterance - overlap > previous.duration_ms / 2.0:
                    limit = (previous.duration_ms / 2.0) / (preutterance - overlap) * preutterance
                limit = min(limit, previous.duration_ms)
                if previous.preutterance_ms < 5.0:
                    limit = min(limit, previous.duration_ms + previous.preutterance_ms - 5.0)
            elif gap < preutterance:
                limit = gap
            if preutterance > limit:
                overlap *= limit / preutterance
                preutterance = limit
            preutterance = max(0.0, preutterance)
            if overlap < 0.0:
                overlap = max(overlap, min(0.0, 35.0 - previous.duration_ms + preutterance))

        preutterance_override = optional_float(note.note.fields.get("PreUtterance"))
        overlap_override = optional_float(note.note.fields.get("VoiceOverlap"))
        if preutterance_override is not None:
            preutterance = preutterance_override
        if overlap_override is not None:
            overlap = overlap_override
        if previous is not None and previous.duration_ms - preutterance < 5.0:
            overlap = max(overlap, 5.0 - (previous.duration_ms - preutterance))

        note.preutterance_ms = round(max(0.0, preutterance), 6)
        note.overlap_ms = round(overlap, 6)
        previous = note


def note_timing(note: PlacedNote, following: PlacedNote | None, smooth: bool = False) -> NoteTiming:
    """Derive the segment and the buffer to request from the resampler.

    smooth holds the note until it overlaps the following one by MIN_JOIN_MS.
    A negative overlap is a deliberate gap before a plosive and stays.
    """
    tail_intrude = 0.0
    tail_overlap = 0.0
    if following is not None and is_adjacent(note, following):
        tail_intrude = max(following.preutterance_ms, following.preutterance_ms - following.overlap_ms)
        tail_overlap = max(following.overlap_ms, 0.0)
        if smooth and following.overlap_ms >= 0.0:
            tail_overlap = max(tail_overlap, MIN_JOIN_MS)
    length = max(0.0, note.duration_ms + note.preutterance_ms - tail_intrude + tail_overlap)

    # A preutterance longer than the oto value pulls the sample start back.
    entry = note.entry
    rate = note.consonant_rate
    pulled = max(0.0, min(round(note.preutterance_ms / rate - entry.preutter, 3), max(0.0, entry.offset)))
    skip = max(0.0, (entry.preutter + pulled) * rate - note.preutterance_ms)
    fixed_requested = entry.consonant + pulled
    if entry.base.endswith(VOICE_END_TOKENS):
        # The voice dies away here on purpose; there is no vowel to keep.
        required = (math.floor((length + skip) / 50.0 + 0.5) + 1.0) * 50.0
        fixed = min(fixed_requested, (required - 1.0) / rate)
    else:
        fixed = min(fixed_requested, max(0.0, length + skip - MIN_VOWEL_MS))
        required = (math.floor(max(length + skip, fixed * rate) / 50.0 + 0.5) + 1.0) * 50.0
    return NoteTiming(
        position_ms=note.start_ms - note.preutterance_ms,
        length_ms=length,
        skip_ms=skip,
        offset_ms=entry.offset - pulled,
        required_ms=required,
        fixed_ms=fixed,
        cutoff_ms=entry.cutoff - pulled if entry.cutoff < 0.0 else entry.cutoff,
        fixed_requested_ms=fixed_requested,
    )
