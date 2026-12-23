"""Voicebank lookup: oto.ini entries, prefix.map, and alias selection."""
from __future__ import annotations

import re
import wave
from dataclasses import dataclass
from pathlib import Path

from .ust import NOTE_NAME, midi_to_name, note_to_midi, read_text

PITCH_SUFFIX = re.compile(r"([A-G]#?-?\d)$")


@dataclass(frozen=True)
class OtoEntry:
    """One oto.ini line. Times are milliseconds; pitch comes from the folder."""

    wav: Path
    alias: str
    base: str
    pitch_tag: str | None = None
    folder: str = ""
    pitch: int | None = None
    offset: float = 0.0
    consonant: float = 0.0
    cutoff: float = 0.0
    preutter: float = 0.0
    overlap: float = 0.0


def strip_pitch(alias: str) -> tuple[str, str | None]:
    match = PITCH_SUFFIX.search(alias)
    if match is None:
        return alias, None
    return alias[: match.start()], match.group(1)


def parse_oto(voicebank: Path) -> list[OtoEntry]:
    entries: list[OtoEntry] = []
    for oto in sorted(voicebank.rglob("oto.ini")):
        folder_pitch = None
        match = NOTE_NAME.search(oto.parent.name)
        if match:
            try:
                folder_pitch = note_to_midi(match.group(0))
            except ValueError:
                folder_pitch = None

        for raw in read_text(oto).splitlines():
            line = raw.strip()
            if not line or line.startswith(";") or "=" not in line:
                continue
            wav_name, rest = line.split("=", 1)
            fields = rest.split(",")
            if len(fields) < 2:
                continue
            # UTAU names an entry without an alias after its file.
            alias = fields[0].strip() or Path(wav_name.strip()).stem
            try:
                offset = float(fields[1])
                consonant = float(fields[2]) if len(fields) > 2 and fields[2] else 0.0
                cutoff = float(fields[3]) if len(fields) > 3 and fields[3] else 0.0
                preutter = float(fields[4]) if len(fields) > 4 and fields[4] else 0.0
                overlap = float(fields[5]) if len(fields) > 5 and fields[5] else 0.0
            except ValueError:
                continue
            wav = oto.parent / wav_name.strip()
            # Old banks list samples they do not have; another alias can sing instead.
            if not wav.is_file():
                continue
            base, pitch_tag = strip_pitch(alias)
            entries.append(
                OtoEntry(
                    wav=wav,
                    alias=alias,
                    base=base,
                    pitch_tag=pitch_tag,
                    folder=oto.parent.name,
                    pitch=folder_pitch,
                    offset=offset,
                    consonant=consonant,
                    cutoff=cutoff,
                    preutter=preutter,
                    overlap=overlap,
                )
            )
    return entries


def parse_prefix_map(voicebank: Path) -> dict[str, str]:
    candidates = [voicebank / "prefix.map"]
    candidates.extend(sorted(voicebank.rglob("prefix.map")))
    for path in candidates:
        if not path.is_file():
            continue
        mapping: dict[str, str] = {}
        for raw in read_text(path).splitlines():
            line = raw.strip()
            if not line or line.startswith(";"):
                continue
            parts = line.replace("=", " ").split()
            if len(parts) >= 2 and NOTE_NAME.fullmatch(parts[0]):
                mapping[parts[0]] = parts[1]
        if mapping:
            return mapping
    return {}


def lyric_matches(entry: OtoEntry, lyric: str) -> bool:
    return entry.base == lyric or entry.alias == lyric


def vcv_matches(entry: OtoEntry, lyric: str) -> bool:
    parts = entry.base.split()
    return bool(parts) and parts[-1] == lyric


def prefix_matches(entry: OtoEntry, prefix: str | None) -> bool:
    if not prefix:
        return False
    if entry.pitch_tag == prefix:
        return True
    return entry.folder.startswith(prefix)


def find_alias(entries: list[OtoEntry], lyric: str, suffix: str | None) -> list[OtoEntry]:
    """Entries named `lyric`, or first `lyric` plus the prefix.map suffix, as UTAU looks them up."""
    if suffix:
        matches = [entry for entry in entries if entry.alias == lyric + suffix]
        if matches:
            return matches
    return [entry for entry in entries if lyric_matches(entry, lyric)]


def closest_pitch_entry(entries: list[OtoEntry], midi: int) -> OtoEntry | None:
    if not entries:
        return None
    return min(
        entries,
        key=lambda entry: abs(entry.pitch - midi) if entry.pitch is not None else 999,
    )


def select_entry(
    entries: list[OtoEntry],
    lyric: str,
    midi: int,
    prefix_map: dict[str, str],
) -> OtoEntry | None:
    search_lyric = lyric[1:] if lyric.startswith("?") else lyric
    prefix = None if lyric.startswith("?") else prefix_map.get(midi_to_name(midi))
    matches = find_alias(entries, search_lyric, prefix)
    if not matches:
        # UTAU can omit the VCV prefix when a note inherits it from context.
        matches = [entry for entry in entries if vcv_matches(entry, search_lyric)]
    if not matches and " " in search_lyric:
        # A VCV score on a CV voicebank: "a か" is sung with "か".
        matches = find_alias(entries, search_lyric.split()[-1], prefix)
    if not matches:
        return None

    preferred = [entry for entry in matches if prefix_matches(entry, prefix)]
    if preferred:
        matches = preferred

    return closest_pitch_entry(matches, midi)


def probe_wav(path: Path) -> tuple[int, int] | None:
    try:
        with wave.open(str(path), "rb") as handle:
            return handle.getframerate(), handle.getnframes()
    except (OSError, wave.Error):
        return None
