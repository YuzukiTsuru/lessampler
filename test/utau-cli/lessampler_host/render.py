"""Render a UST: one resampler call per note, then one assembly call."""
from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import wave
from collections.abc import Sequence
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, replace
from pathlib import Path

from .breath import (
    BREATH_ENVELOPE,
    breath_alias,
    breath_vowel,
    find_breath_entry,
    follow_voice,
    is_breath_lyric,
    is_silence_lyric,
    make_breath_segment,
    surrounding_lyric,
)
from .expression import load_expression
from .lyrics import fit_lyric, is_plain_song
from .oto import OtoEntry, parse_oto, parse_prefix_map, probe_wav, select_entry
from .pitch import SongPitch, pitchbend_string
from .placement import MIN_VOWEL_MS, NoteTiming, PlacedNote, is_adjacent, note_timing, place_note, resolve_overlaps
from .plan import DEFAULT_ENVELOPE, PlanNote, format_plan
from .ust import ADJACENT_MS, TimedNote, midi_to_name, parse_float, parse_ust, timed_notes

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
    dynamics: float = 1.0
    expression: Path | None = None
    auto_vibrato: bool | None = None
    auto_portamento: bool | None = None
    # Resampler processes to run at once; None uses every CPU.
    jobs: int | None = None
    # Folder that keeps rendered notes, so an edited song renders only its changes.
    cache: Path | None = None
    # Print "progress <done> <total>" while the notes render.
    progress: bool = False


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


def file_stamp(path: Path) -> str:
    try:
        status = path.stat()
    except OSError:
        return "missing"
    return f"{status.st_size}:{status.st_mtime_ns}"


def note_key(command: list[str]) -> str:
    """Name everything a rendered note depends on: engine, settings, sample and arguments."""
    engine, sample = Path(command[0]), Path(command[1])
    files = (engine, engine.with_name("lessampler.less"), sample, sample.with_name("lessvoice.less"))
    parts = [command[0], command[1], *command[3:], *map(file_stamp, files)]
    return hashlib.sha256("\0".join(parts).encode()).hexdigest()


def render_note(command: list[str], cache: Path | None) -> subprocess.CompletedProcess[str]:
    if cache is None:
        return run_tool(command)
    output = Path(command[2])
    kept = cache / f"{note_key(command)}.wav"
    if kept.is_file():
        shutil.copyfile(kept, output)
        return subprocess.CompletedProcess(command, 0, "", "")
    result = run_tool(command)
    # The first run writes lessampler.less, so name the note after it.
    kept = cache / f"{note_key(command)}.wav"
    if result.returncode == 0 and output.is_file():
        temporary = kept.with_name(f"{kept.stem}-{output.parent.name}-{output.stem}.tmp")
        shutil.copyfile(output, temporary)
        temporary.replace(kept)
    return result


def load_options_expression(options: RenderOptions) -> Expression:
    expression = load_expression(options.expression)
    for name in ("vibrato", "portamento"):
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
    previous: TimedNote | None = None
    aliases = {name for entry in bank.entries for name in (entry.alias, entry.base)}
    plain_song = is_plain_song(fields.get("Lyric", "") for fields in notes)
    for note in timed_notes(notes, tempo):
        attached = previous is not None and note.start_ms - previous.end_ms <= ADJACENT_MS
        if attached and breath_alias(note.lyric) is not None:
            note = follow_voice(note, previous)
        elif not is_breath_lyric(note.lyric) and not is_silence_lyric(note.lyric):
            before = previous.lyric if attached and previous is not None else None
            note = replace(note, lyric=fit_lyric(note.lyric, before, aliases, plain_song))
        entry = select_entry(bank.entries, note.lyric, note.midi, bank.prefix_map)
        # A breath alias of the voicebank ("a R吐") is an ordinary note: it
        # crossfades out of the vowel before it. Other markers become breaths.
        if is_breath_lyric(note.lyric) and (entry is None or breath_alias(note.lyric) is None):
            breaths.append(note)
            continue
        if entry is None:
            if not is_silence_lyric(note.lyric):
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
        previous = note
    resolve_overlaps(placed)
    return placed, breaths, unknown


def phrase_start_envelope(note: PlacedNote) -> str:
    """Fade in over the overlap, which may still hold the sound recorded before the sample.

    UTAU writes its stock 5 ms fade into every tuned note, so only another
    start counts as a choice of the author.
    """
    envelope = note.note.fields.get("Envelope") or DEFAULT_ENVELOPE
    if not envelope.startswith("0,5,"):
        return envelope
    attack = max(5.0, min(note.overlap_ms, note.preutterance_ms))
    return envelope.replace("0,5,", f"0,{attack:g},", 1)


def worker_count(options: RenderOptions) -> int:
    return max(1, options.jobs if options.jobs is not None else os.cpu_count() or 1)


def render_notes(
    placed: Sequence[PlacedNote],
    options: RenderOptions,
    sample_rate: int,
    tempo: float,
    default_flags: str,
    expression: Expression,
    work: Path,
) -> list[PlanNote]:
    pitch = SongPitch([note.note for note in placed], expression, [note.preutterance_ms for note in placed])
    timings: list[NoteTiming] = []
    commands: list[list[str]] = []
    # Notes of one sample run in order, so only the first has to analyze it.
    by_sample: dict[Path, list[int]] = {}
    for index, note in enumerate(placed):
        following = placed[index + 1] if index + 1 < len(placed) else None
        timing = note_timing(note, following, options.join == "smooth")
        if timing.fixed_ms < timing.fixed_requested_ms - 1e-6:
            print(
                f"[warn] note {index} ({note.entry.alias}): fixed {timing.fixed_requested_ms:.1f}ms "
                f"capped to {timing.fixed_ms:.1f}ms to keep {MIN_VOWEL_MS:.0f}ms of vowel",
                file=sys.stderr,
            )

        fields = note.note.fields
        buffer_start_ms = note.start_ms - note.preutterance_ms - timing.skip_ms
        timings.append(timing)
        by_sample.setdefault(note.entry.wav, []).append(index)
        commands.append(
            [
                str(options.lessampler),
                str(note.entry.wav),
                str(work / f"note-{index:04d}.wav"),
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
                pitchbend_string(pitch, index, buffer_start_ms, timing.required_ms, sample_rate, tempo),
            ]
        )

    if options.cache is not None:
        options.cache.mkdir(parents=True, exist_ok=True)
    results: dict[int, subprocess.CompletedProcess[str]] = {}
    lock = threading.Lock()

    def render_sample(indices: list[int]) -> None:
        for i in indices:
            result = render_note(commands[i], options.cache)
            with lock:
                results[i] = result
                if options.progress:
                    print(f"progress {len(results)} {len(commands)}", flush=True)

    with ThreadPoolExecutor(worker_count(options)) as executor:
        # list() raises what a worker raised.
        list(executor.map(render_sample, by_sample.values()))

    segments: list[PlanNote] = []
    last_rendered: PlacedNote | None = None
    for index, (note, timing) in enumerate(zip(placed, timings)):
        output = Path(commands[index][2])
        if results[index].returncode != 0 or not output.is_file():
            print(f"[warn] note {index} failed: {failure(results[index])}", file=sys.stderr)
            continue
        previous = placed[index - 1] if index > 0 else None
        # A failed note leaves a hole, so nothing joins across it.
        connected = last_rendered is not None and last_rendered is previous and is_adjacent(last_rendered, note)
        segments.append(
            PlanNote(
                output,
                timing.position_ms,
                timing.length_ms,
                timing.skip_ms,
                (note.note.fields.get("Envelope") or DEFAULT_ENVELOPE) if connected else phrase_start_envelope(note),
                connected=connected,
                pitch=note.note.midi,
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
    level = float(breath_options["level"])
    segments: list[PlanNote | None] = []
    for breath in breaths:
        # Stop before the consonant of the next note.
        following_ms = min(
            (note.start_ms - note.preutterance_ms for note in placed if note.start_ms >= breath.end_ms - ADJACENT_MS),
            default=breath.end_ms,
        )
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
                min(breath.end_ms, following_ms) - breath.start_ms,
                breath.midi,
                tempo,
                parse_float(breath.fields.get("Intensity", "100"), 100.0) * level,
                breath.index,
                BREATH_ENVELOPE,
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
    plan.write_text(format_plan(segments, output, sample_rate, master, options.join, options.dynamics), encoding="utf-8")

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
