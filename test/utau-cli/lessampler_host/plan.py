"""The TOML plan consumed by `lessampler --plan` and `--feature-plan`."""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path

DEFAULT_ENVELOPE = "0,5,35,0,100,100,0,%,0,10,100"


@dataclass(frozen=True)
class PlanNote:
    """One rendered buffer placed on the song timeline."""

    input: Path
    position_ms: float
    length_ms: float
    skip_ms: float = 0.0
    envelope: str = DEFAULT_ENVELOPE
    # Sung directly after the previous note, so the wavtool may join them.
    connected: bool = False
    # MIDI number of a sung note, for the phrase dynamics.
    pitch: int | None = None


def toml_quote(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def format_plan(notes: list[PlanNote], output: Path, sample_rate: int, master: str, join: str = "classic",
                dynamics: float = 0.0) -> str:
    lines = [
        f"output = {toml_quote(str(output))}",
        f"sample_rate = {sample_rate}",
        "channels = 1",
        "peak_normalize = 0.99",
        f"master = {toml_quote(master)}",
        f"join = {toml_quote(join)}",
        f"dynamics = {dynamics:.3f}",
        "",
    ]
    for note in notes:
        lines.extend(
            [
                "[[notes]]",
                f"input = {toml_quote(str(note.input))}",
                f"position_ms = {note.position_ms:.6f}",
                f"skip_ms = {note.skip_ms:.6f}",
                f"length_ms = {note.length_ms:.6f}",
                f"envelope = {toml_quote(note.envelope)}",
            ]
        )
        if note.connected:
            lines.append("connected = true")
        if note.pitch is not None:
            lines.append(f"pitch = {note.pitch}")
        lines.append("")
    return "\n".join(lines)
