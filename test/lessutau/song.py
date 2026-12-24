"""Songs as the editor sees them: notes at ticks, read from and written to UST."""
from __future__ import annotations

import math
import re
import sys
from dataclasses import replace
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "utau-cli"))

from lessampler_host.expression import default_expression  # noqa: E402
from lessampler_host.oto import parse_oto, parse_prefix_map  # noqa: E402
from lessampler_host.pitch import SongPitch  # noqa: E402
from lessampler_host.placement import note_timing  # noqa: E402
from lessampler_host.render import Voicebank, place_notes  # noqa: E402
from lessampler_host.ust import parse_float, parse_ust, timed_notes  # noqa: E402

Song = dict[str, object]
PITCH_STEP_MS = 5.0
SHORTEST_TICKS = 15
MAXIMUM_NOTES = 20_000
# These follow from the place of a note in the editor.
PLACE_FIELDS = {"Length", "Lyric", "NoteNum", "Tempo"}
FIELD_NAME = re.compile(r"[A-Za-z$@][A-Za-z0-9_$@]{0,39}")


def one_line(text: object, limit: int = 4000) -> str:
    return re.sub(r"[\x00-\x1f\x7f]", " ", str(text)).strip()[:limit]


def read_song(path: Path) -> Song:
    tempo, flags, fields = parse_ust(path)
    tempos = [{"tick": 0, "bpm": tempo}]
    notes = []
    tick = 0
    for note in fields:
        length = int(parse_float(note.get("Length", "0")))
        if length <= 0:
            continue
        bpm = parse_float(note.get("Tempo", ""), 0.0)
        if bpm > 0.0 and bpm != tempos[-1]["bpm"]:
            if tempos[-1]["tick"] == tick:
                tempos.pop()
            tempos.append({"tick": tick, "bpm": bpm})
        lyric = note.get("Lyric", "").strip()
        if lyric and lyric.upper() != "R":
            kept = {key: value for key, value in note.items() if key not in PLACE_FIELDS and value}
            midi = int(parse_float(note.get("NoteNum", "60"), 60.0))
            notes.append({"tick": tick, "length": length, "midi": midi, "lyric": lyric, "fields": kept})
        tick += length
    return {"flags": flags, "tempos": tempos, "notes": notes}


def clean_song(value: object) -> Song:
    """Check a song from the browser. UST holds one voice, so a note ends where the next one starts."""
    if not isinstance(value, dict):
        raise ValueError("not a song")
    tempos = sorted(
        ({"tick": max(0, int(item["tick"])), "bpm": float(item["bpm"])} for item in value["tempos"]),
        key=lambda item: item["tick"],
    )
    if not tempos or not all(10.0 <= item["bpm"] <= 1000.0 for item in tempos):
        raise ValueError("bad tempo")
    tempos[0]["tick"] = 0
    if len(value["notes"]) > MAXIMUM_NOTES:
        raise ValueError("too many notes")
    notes = []
    for item in sorted(value["notes"], key=lambda item: int(item["tick"])):
        note = {
            "id": one_line(item.get("id", ""), 40),
            "tick": max(0, int(item["tick"])),
            "length": max(SHORTEST_TICKS, int(item["length"])),
            "midi": max(12, min(119, int(item["midi"]))),
            "lyric": one_line(item["lyric"], 100) or "あ",
            "fields": {
                key: one_line(text)
                for key, text in item.get("fields", {}).items()
                if FIELD_NAME.fullmatch(key) and key not in PLACE_FIELDS and one_line(text)
            },
        }
        if notes and notes[-1]["tick"] + notes[-1]["length"] > note["tick"]:
            notes[-1]["length"] = note["tick"] - notes[-1]["tick"]
            if notes[-1]["length"] < SHORTEST_TICKS:
                notes.pop()
        notes.append(note)
    return {"flags": one_line(value.get("flags", "")), "tempos": tempos, "notes": notes}


def ust_notes(song: Song) -> tuple[list[dict[str, str]], list[str | None]]:
    """Return the UST notes, with rests in the gaps, and the editor id of each."""
    fields: list[dict[str, str]] = []
    ids: list[str | None] = []
    tempos = song["tempos"]
    bpm = tempos[0]["bpm"]

    def add(tick: int, length: int, lyric: str, midi: int, extra: dict[str, str], name: str | None) -> None:
        nonlocal bpm
        now = [item["bpm"] for item in tempos if item["tick"] <= tick][-1]
        entry = {"Length": str(length), "Lyric": lyric, "NoteNum": str(midi), **extra}
        if now != bpm:
            entry["Tempo"] = repr(float(now))
            bpm = now
        fields.append(entry)
        ids.append(name)

    tick = 0
    for note in song["notes"]:
        # A tempo change inside a rest splits the rest.
        stops = [item["tick"] for item in tempos if tick < item["tick"] < note["tick"]] + [note["tick"]]
        for stop in stops:
            if stop > tick:
                add(tick, stop - tick, "R", 60, {}, None)
                tick = stop
        add(tick, note["length"], note["lyric"], note["midi"], note["fields"], note["id"])
        tick += note["length"]
    return fields, ids


def ust_bytes(song: Song, name: str, for_utau: bool = False) -> bytes:
    lines = ["[#VERSION]", "UST Version1.2", "[#SETTING]", f"Tempo={float(song['tempos'][0]['bpm'])!r}", "Tracks=1",
             f"ProjectName={one_line(name, 100)}", "Mode2=True"]
    if song["flags"]:
        lines.append(f"Flags={song['flags']}")
    for index, fields in enumerate(ust_notes(song)[0]):
        lines.append(f"[#{index:04d}]")
        lines.extend(f"{key}={value}" for key, value in fields.items())
    lines.append("[#TRACKEND]")
    text = "\r\n".join(lines) + "\r\n"
    if for_utau:
        try:
            return text.encode("cp932")
        except UnicodeEncodeError:
            pass
    return text.encode("utf-8")


class Banks:
    """Parsed voicebanks, read again when an oto.ini changes."""

    def __init__(self) -> None:
        self.kept: dict[Path, tuple[tuple[int, ...], Voicebank]] = {}

    def get(self, folder: Path) -> Voicebank:
        stamp = tuple(path.stat().st_mtime_ns for path in sorted(folder.rglob("oto.ini")))
        kept = self.kept.get(folder)
        if kept is None or kept[0] != stamp:
            kept = (stamp, Voicebank(parse_oto(folder), parse_prefix_map(folder)))
            self.kept[folder] = kept
        return replace(kept[1], sample_rate=0)


def analyze_song(song: Song, bank: Voicebank, expression: dict[str, dict[str, object]] | None = None) -> dict[str, object]:
    """What the host will sing: the sample, the timing and the pitch curve of every note."""
    fields, ids = ust_notes(song)
    tempo = song["tempos"][0]["bpm"]
    placed, breaths, unknown = place_notes(fields, tempo, bank)
    pitch = SongPitch(
        [note.note for note in placed], expression or default_expression(), [note.preutterance_ms for note in placed]
    )
    notes = {}
    for index, note in enumerate(placed):
        following = placed[index + 1] if index + 1 < len(placed) else None
        timing = note_timing(note, following, True)
        count = math.ceil(note.duration_ms / PITCH_STEP_MS) + 1
        vibrato = pitch.curves[index].vibrato
        notes[ids[note.note.index]] = {
            "alias": note.entry.alias,
            "sample": f"{note.entry.folder}/{note.entry.wav.name}",
            "start_ms": note.start_ms,
            "duration_ms": note.duration_ms,
            "preutterance_ms": note.preutterance_ms,
            "overlap_ms": note.overlap_ms,
            "consonant_ms": timing.fixed_ms * note.consonant_rate - timing.skip_ms,
            "length_ms": timing.length_ms,
            # Semitones, one value every PITCH_STEP_MS from the start of the note.
            "pitch": [round(pitch.value(index, note.start_ms + i * PITCH_STEP_MS) / 10.0, 3) for i in range(count)],
            "vibrato": list(vibrato) if vibrato else None,
        }
    end = max((note.end_ms for note in timed_notes(fields, tempo)), default=0.0)
    return {
        "pitch_step_ms": PITCH_STEP_MS,
        "end_ms": end,
        "notes": notes,
        "missing": [ids[note.index] for note in unknown],
        "breaths": [ids[note.index] for note in breaths],
    }
