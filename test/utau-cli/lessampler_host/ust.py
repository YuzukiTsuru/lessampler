"""UST parsing: notes, timing, and the per-note pitch fields."""
from __future__ import annotations

import re
from collections.abc import Iterator
from dataclasses import dataclass
from pathlib import Path

NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
NOTE_OFFSETS = {name: index for index, name in enumerate(NOTE_NAMES)}
NOTE_NAME = re.compile(r"([A-G]#?)(-?\d)")
TICKS_PER_QUARTER = 480

# Tick-derived times differ by a few ULPs even for adjacent notes.
ADJACENT_MS = 1e-4

Vibrato = tuple[float, float, float, float, float, float]


@dataclass(frozen=True)
class TimedNote:
    """A sounding UST note on the song timeline. Rests only advance time."""

    index: int
    fields: dict[str, str]
    lyric: str
    midi: int
    start_ms: float
    duration_ms: float

    @property
    def end_ms(self) -> float:
        return self.start_ms + self.duration_ms


def decode_text(data: bytes) -> str:
    for encoding in ("utf-8-sig", "utf-8", "cp932", "shift_jis", "utf-16"):
        try:
            return data.decode(encoding)
        except UnicodeDecodeError:
            continue
    return data.decode("cp932", errors="replace")


def read_text(path: Path) -> str:
    return decode_text(path.read_bytes())


def note_to_midi(name: str) -> int:
    match = NOTE_NAME.fullmatch(name)
    if not match:
        raise ValueError(f"invalid note name: {name}")
    return (int(match.group(2)) + 1) * 12 + NOTE_OFFSETS[match.group(1)]


def midi_to_name(number: int) -> str:
    return f"{NOTE_NAMES[number % 12]}{number // 12 - 1}"


def parse_ust(path: Path) -> tuple[float, str, list[dict[str, str]]]:
    tempo = 120.0
    flags = ""
    notes: list[dict[str, str]] = []
    current: dict[str, str] = {}
    section: str | None = None

    for raw in read_text(path).splitlines():
        line = raw.strip()
        if not line or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            if section is not None and section.startswith("#") and section[1:].isdigit():
                notes.append(current)
            section = line[1:-1].strip()
            current = {}
            continue
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip()
        value = value.strip()
        if section == "#SETTING":
            if key == "Tempo":
                try:
                    tempo = float(value)
                except ValueError:
                    pass
            elif key == "Flags":
                flags = value
        elif section is not None and section.startswith("#") and section[1:].isdigit():
            current[key] = value

    if section is not None and section.startswith("#") and section[1:].isdigit():
        notes.append(current)
    return tempo, flags, notes


def timed_notes(notes: list[dict[str, str]], tempo: float) -> Iterator[TimedNote]:
    """Yield every note that has a length, a lyric, and a valid pitch.

    A Tempo field changes the tempo from its note on.
    """
    base_ms = 0.0
    tick = 0
    for index, fields in enumerate(notes):
        try:
            length = int(fields.get("Length", "0"))
        except ValueError:
            continue
        if length <= 0:
            continue
        changed = parse_float(fields.get("Tempo", ""), tempo)
        if changed > 0.0 and changed != tempo:
            base_ms += tick * 60_000.0 / (tempo * TICKS_PER_QUARTER)
            tick = 0
            tempo = changed
        start_ms = base_ms + tick * 60_000.0 / (tempo * TICKS_PER_QUARTER)
        tick += length
        lyric = fields.get("Lyric", "").strip()
        if not lyric or lyric.upper() == "R":
            continue
        try:
            midi = int(fields.get("NoteNum", "60"))
        except ValueError:
            continue
        yield TimedNote(index, fields, lyric, midi, start_ms, length * 60_000.0 / (tempo * TICKS_PER_QUARTER))


def parse_float(value: str, default: float = 0.0) -> float:
    try:
        return float(value.strip())
    except ValueError:
        return default


def optional_float(value: str | None) -> float | None:
    if value is None or not value.strip():
        return None
    return parse_float(value)


def pitch_points(note: dict[str, str]) -> list[tuple[float, float]]:
    pbs = note.get("PBS", "").strip()
    pbw = note.get("PBW", "").strip()
    pby = note.get("PBY", "").strip()
    if not pbs and not pbw and not pby:
        return []

    if pbs:
        parts = pbs.split(";" if ";" in pbs else ",")
        start_x = parse_float(parts[0])
        start_y = parse_float(parts[1]) if len(parts) > 1 else 0.0
    else:
        start_x = 0.0
        start_y = 0.0

    widths = [parse_float(part) for part in pbw.split(",") if part.strip()] if pbw else []
    values = [parse_float(part) for part in pby.split(",") if part.strip()] if pby else []
    while len(values) < len(widths):
        values.append(0.0)

    points = [(start_x, start_y)]
    position = start_x
    for width, value in zip(widths, values):
        position += width
        points.append((position, value))
    return points


def pitch_shapes(note: dict[str, str], count: int) -> list[str]:
    """Return the PBM shape of each curve segment: "" (S), "s", "r", or "j"."""
    shapes = [part.strip().lower() for part in note.get("PBM", "").split(",")]
    shapes = [shape if shape in ("s", "r", "j") else "" for shape in shapes[:count]]
    return shapes + [""] * (count - len(shapes))


def parse_vbr(note: dict[str, str]) -> Vibrato | None:
    """Return (length%, period_ms, depth_cents, fade_in%, fade_out%, phase%)."""
    text = note.get("VBR", "").strip()
    if not text:
        return None
    fields = [part.strip() for part in text.split(",")]
    if len(fields) < 3:
        return None
    try:
        length = max(0.0, min(100.0, parse_float(fields[0])))
        period = max(5.0, min(500.0, parse_float(fields[1])))
        depth = max(0.0, min(200.0, parse_float(fields[2])))
        fade_in = max(0.0, min(100.0, parse_float(fields[3]))) if len(fields) > 3 else 0.0
        fade_out = max(0.0, min(100.0, parse_float(fields[4]))) if len(fields) > 4 else 0.0
        phase = max(0.0, min(100.0, parse_float(fields[5]))) if len(fields) > 5 else 0.0
    except ValueError:
        return None
    if length <= 0.0 or depth <= 0.0:
        return None
    return length, period, depth, fade_in, fade_out, phase
