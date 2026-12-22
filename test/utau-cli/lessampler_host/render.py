"""Render a UST: one resampler call per note, then one assembly call."""
from __future__ import annotations

import subprocess
import sys
import tempfile
import wave
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from .breath import (
    auto_breath_slots,
    breath_alias,
    breath_vowel,
    find_breath_entry,
    is_breath_lyric,
    make_breath_segment,
    surrounding_lyric,
)
from .expression import auto_portamento_glide, load_expression
from .oto import OtoEntry, parse_oto, parse_prefix_map, probe_wav, select_entry
from .pitch import pitchbend_string, previous_pitch_context
from .placement import MIN_VOWEL_MS, PlacedNote, is_adjacent, note_timing, place_note, resolve_overlaps
from .plan import DEFAULT_ENVELOPE, PlanNote, format_plan
from .ust import TimedNote, midi_to_name, parse_float, parse_ust, timed_notes

Expression = dict[str, dict[str, object]]


@dataclass(frozen=True)
class RenderOptions:
    ust: Path
    voicebank: Path
    output: Path
    lessampler: Path
    # The wavtool is the lessampler binary itself unless overridden.
    wavtool: Path | None = None
    # At most one of the two neural song modes.
    polish: bool = False
    feature: bool = False
    master: str = "warm"
    # "smooth" crossfades, phase-aligns, and level-matches touching notes.
    join: str = "smooth"
    expression: Path | None = None
    auto_breath: bool | None = None
    auto_vibrato: bool | None = None
    auto_portamento: bool | None = None


@dataclass
class Voicebank:
    entries: list[OtoEntry]
    prefix_map: dict[str, str]
    # Shared by every sample a song uses; zero until the first note.
    sample_rate: int = 0


def failure(result: subprocess.CompletedProcess[str]) -> str:
    return result.stderr.strip() or result.stdout.strip()


def run_tool(command: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(command, capture_output=True, text=True)


def load_options_expression(options: RenderOptions) -> Expression:
    expression = load_expression(options.expression)
    for name in ("breath", "vibrato", "portamento"):
        override = getattr(options, f"auto_{name}")
        if override is not None:
            expression[name]["enabled"] = override
    return expression


def place_notes(
    notes: list[dict[str, str]], tempo: float, bank: Voicebank
) -> tuple[list[PlacedNote], list[TimedNote], list[TimedNote]]:
    """Return the sung notes, the explicit breaths, and the unknown lyrics."""
    placed: list[PlacedNote] = []
    breaths: list[TimedNote] = []
    unknown: list[TimedNote] = []
    rates: dict[Path, int] = {}
    for note in timed_notes(notes, tempo):
        if is_breath_lyric(note.lyric):
            breaths.append(note)
            continue
        entry = select_entry(bank.entries, note.lyric, note.midi, bank.prefix_map)
        if entry is None:
            unknown.append(note)
            continue
        if entry.wav not in rates:
            probed = probe_wav(entry.wav)
            rates[entry.wav] = probed[0] if probed else 44100
        rate = rates[entry.wav]
        if bank.sample_rate == 0:
            bank.sample_rate = rate
        elif rate != bank.sample_rate:
            raise SystemExit(f"sample rate changed from {bank.sample_rate} to {rate}")
        placed.append(place_note(note, entry))
    resolve_overlaps(placed)
    return placed, breaths, unknown


def note_pitchbend(
    note: PlacedNote,
    previous: PlacedNote | None,
    buffer_start_ms: float,
    required_ms: float,
    sample_rate: int,
    tempo: float,
    expression: Expression,
) -> str:
    fields = note.note.fields
    previous_midi = previous.note.midi if previous is not None else None
    hold = previous_pitch_context(
        fields,
        note.note.midi,
        previous_midi,
        previous.note.fields if previous is not None else None,
        previous.duration_ms if previous is not None else 0.0,
    )
    portamento_ms = None
    if previous is not None:
        portamento_ms = auto_portamento_glide(
            fields,
            previous_midi,
            note.note.midi,
            note.start_ms - previous.end_ms,
            note.duration_ms,
            expression["portamento"],
        )
    return pitchbend_string(
        fields,
        required_ms,
        sample_rate,
        tempo,
        buffer_start_ms,
        hold,
        note.duration_ms,
        expression,
        portamento_ms,
    )


def render_notes(
    placed: Sequence[PlacedNote],
    options: RenderOptions,
    sample_rate: int,
    tempo: float,
    default_flags: str,
    expression: Expression,
    work: Path,
) -> list[PlanNote]:
    segments: list[PlanNote] = []
    last_rendered: PlacedNote | None = None
    for index, note in enumerate(placed):
        previous = placed[index - 1] if index > 0 else None
        following = placed[index + 1] if index + 1 < len(placed) else None
        timing = note_timing(note, following, options.join == "smooth")
        if timing.fixed_ms < timing.fixed_requested_ms - 1e-6:
            print(
                f"[warn] note {index} ({note.entry.alias}): fixed {timing.fixed_requested_ms:.1f}ms "
                f"capped to {timing.fixed_ms:.1f}ms to keep {MIN_VOWEL_MS:.0f}ms of vowel",
                file=sys.stderr,
            )

        fields = note.note.fields
        buffer_start_ms = -(note.preutterance_ms + timing.skip_ms)
        output = work / f"note-{index:04d}.wav"
        result = run_tool(
            [
                str(options.lessampler),
                str(note.entry.wav),
                str(output),
                midi_to_name(note.note.midi),
                str(note.velocity),
                fields.get("Flags", default_flags),
                f"{timing.offset_ms:.3f}",
                f"{timing.required_ms:.3f}",
                f"{timing.fixed_ms:.3f}",
                f"{timing.cutoff_ms:.3f}",
                fields.get("Intensity", "100"),
                # "Moduration" is UTAU's own spelling.
                fields.get("Modulation", fields.get("Moduration", "0")),
                f"!{tempo:g}",
                note_pitchbend(note, previous, buffer_start_ms, timing.required_ms, sample_rate, tempo, expression),
            ]
        )
        if result.returncode != 0 or not output.is_file():
            print(f"[warn] note {index} failed: {failure(result)}", file=sys.stderr)
            continue
        segments.append(
            PlanNote(
                output,
                timing.position_ms,
                timing.length_ms,
                timing.skip_ms,
                fields.get("Envelope", DEFAULT_ENVELOPE),
                # A failed note leaves a hole, so nothing joins across it.
                connected=last_rendered is not None and last_rendered is previous and is_adjacent(last_rendered, note),
            )
        )
        last_rendered = note
    return segments


def render_breaths(
    notes: list[dict[str, str]],
    placed: Sequence[PlacedNote],
    breaths: Sequence[TimedNote],
    options: RenderOptions,
    bank: Voicebank,
    tempo: float,
    breath_options: dict[str, object],
    work: Path,
) -> list[PlanNote]:
    segments: list[PlanNote | None] = []
    for breath in breaths:
        lyric = surrounding_lyric(notes, breath.index)
        vowel = breath_vowel(lyric) if lyric else None
        entry = find_breath_entry(bank.entries, vowel, breath.midi, bank.prefix_map, breath_alias(breath.lyric))
        segments.append(
            make_breath_segment(
                options.lessampler,
                work,
                f"breath-{breath.index:04d}",
                entry,
                bank.sample_rate,
                breath.start_ms,
                breath.duration_ms,
                breath.midi,
                tempo,
                parse_float(breath.fields.get("Intensity", "100"), 100.0),
                breath.index,
                breath.fields.get("Envelope", DEFAULT_ENVELOPE),
            )
        )

    for slot in auto_breath_slots(placed, breaths, breath_options):
        following = placed[slot.index].note
        vowel = breath_vowel(following.lyric)
        if vowel is None and slot.index > 0:
            vowel = breath_vowel(placed[slot.index - 1].note.lyric)
        segments.append(
            make_breath_segment(
                options.lessampler,
                work,
                f"breath-auto-{slot.index:04d}",
                find_breath_entry(bank.entries, vowel, following.midi, bank.prefix_map),
                bank.sample_rate,
                slot.start_ms,
                slot.duration_ms,
                following.midi,
                tempo,
                float(breath_options["level"]) * 100.0,
                len(notes) + slot.index,
                DEFAULT_ENVELOPE,
            )
        )
    return [segment for segment in segments if segment is not None]


def assemble(segments: list[PlanNote], options: RenderOptions, sample_rate: int, work: Path) -> Path:
    output = options.output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    plan = work / "plan.toml"
    # --polish masters after the neural pass; keep its input raw so the chain
    # is applied exactly once.
    master = "none" if options.polish else options.master
    plan.write_text(format_plan(segments, output, sample_rate, master, options.join), encoding="utf-8")

    if options.feature:
        result = run_tool([str(options.lessampler), "--feature-plan", str(plan)])
        if result.returncode != 0:
            raise SystemExit(result.stderr.strip() or "feature assembly failed")
        return output

    result = run_tool([str(options.wavtool or options.lessampler), "--plan", str(plan)])
    if result.returncode != 0:
        raise SystemExit(result.stderr.strip() or "wavtool assembly failed")
    if options.polish:
        mix = output.with_name(output.stem + "-mix" + output.suffix)
        output.replace(mix)
        result = run_tool([str(options.lessampler), "--polish", str(mix), str(output), options.master])
        if result.returncode != 0:
            mix.replace(output)
            raise SystemExit(result.stderr.strip() or "neural polish failed")
    return output


def render(options: RenderOptions) -> None:
    tempo, default_flags, notes = parse_ust(options.ust)
    entries = parse_oto(options.voicebank)
    if not entries:
        raise SystemExit(f"no oto.ini entries found under {options.voicebank}")
    if not options.lessampler.is_file():
        raise SystemExit(f"lessampler binary not found: {options.lessampler}")
    if options.wavtool is not None and not options.wavtool.is_file():
        raise SystemExit(f"wavtool binary not found: {options.wavtool}")

    expression = load_options_expression(options)
    bank = Voicebank(entries, parse_prefix_map(options.voicebank))
    placed, breaths, unknown = place_notes(notes, tempo, bank)

    with tempfile.TemporaryDirectory(prefix="lessampler-ust-") as temporary:
        work = Path(temporary)
        sung = render_notes(placed, options, bank.sample_rate, tempo, default_flags, expression, work)
        if not sung:
            raise SystemExit("no notes rendered")
        breath_segments = render_breaths(
            notes, placed, breaths, options, bank, tempo, expression["breath"], work
        )
        output = assemble(sung + breath_segments, options, bank.sample_rate, work)

    with wave.open(str(output), "rb") as handle:
        duration = handle.getnframes() / handle.getframerate()
    for note in unknown:
        print(f"[warn] note {note.index}: no oto entry for {note.lyric!r}", file=sys.stderr)
    suffix = " (features)" if options.feature else (" (polished)" if options.polish else "")
    breath_text = f", {len(breath_segments)} breaths" if breath_segments else ""
    print(f"rendered {len(sung)}/{len(notes)} notes{breath_text}, {duration:.3f}s{suffix} -> {options.output}")
