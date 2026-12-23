#!/usr/bin/env python3
"""Find audible faults in a rendered UST by comparing it with the voicebank.

The recordings tell what every moment of the song should contain: the UTAU
placement says which part of which sample sounds when. For each 5 ms the check
compares the render with that part of the recording and reports

  pop      a sudden onset that the recording does not have
  extra    a sound that is much louder than in the recording (pops, hiss)
  missing  a sound that is much quieter than in the recording
  buzz     voice where the recording has breath, a consonant or silence
  rough    noise where the recording has clear voice
  pitch    voice away from the pitch the song asks for
  level    a vowel much louder or quieter than the vowels around it

Needs numpy. Exits with 1 when something is found.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "utau-cli"))

from lessampler_host.breath import breath_alias  # noqa: E402
from lessampler_host.oto import parse_oto, parse_prefix_map  # noqa: E402
from lessampler_host.pitch import SongPitch  # noqa: E402
from lessampler_host.placement import note_timing  # noqa: E402
from lessampler_host.render import Voicebank, place_notes  # noqa: E402
from lessampler_host.ust import parse_ust, timed_notes  # noqa: E402

HOP_S = 0.005
WINDOW_S = 0.030
# Low band: the voice. High band: hiss and brightness.
BANDS = ((100.0, 2000.0), (3000.0, 10000.0))
LOUDNESS, ONSET = 2, 3  # further columns: K-weighted level, level of 6 ms windows
TRACKS = 4
ONSET_S = 0.006
POP_DB = (12.0, 10.0)  # rise within 10 ms, and beyond the recording
SLACK = 5  # frames of timing tolerance
FLOOR_DB = -90.0
AUDIBLE_DB = -27.0  # below the vowels
EXTRA_DB = (9.0, 10.0)
MISSING_DB = 12.0
NASAL_DB = 6.0  # a closed mouth is quieter than a vowel
SOFT_DB = -14.0  # loudest breath in a rest, below the vowels
LEVEL_DB = 6.0
MINIMUM_MS = 20.0


@dataclass
class Features:
    bands: np.ndarray  # (frames, TRACKS) dB
    voice: np.ndarray  # strongest periodicity
    correlation: np.ndarray  # (frames, lags)


def read(path: Path) -> tuple[int, np.ndarray]:
    with wave.open(str(path), "rb") as handle:
        width, channels = handle.getsampwidth(), handle.getnchannels()
        data = handle.readframes(handle.getnframes())
        rate = handle.getframerate()
    if width == 2:
        samples = np.frombuffer(data, "<i2") / 32768.0
    elif width == 3:
        raw = np.frombuffer(data, np.uint8).reshape(-1, 3).astype(np.int32)
        value = raw[:, 0] | raw[:, 1] << 8 | raw[:, 2] << 16
        samples = (value - ((value & 0x800000) << 1)) / 8388608.0
    else:
        raise SystemExit(f"{path}: only 16 and 24 bit PCM is supported")
    return rate, samples.reshape(-1, channels).mean(axis=1)


def analyze(samples: np.ndarray, rate: int) -> Features:
    size = int(WINDOW_S * rate)
    count = int(len(samples) / rate / HOP_S)
    padded = np.concatenate([np.zeros(size // 2), samples, np.zeros(size)])
    starts = (np.arange(count) * HOP_S * rate).astype(int)
    fft_size = 1 << (2 * size - 1).bit_length()
    frequency = np.fft.rfftfreq(fft_size, 1.0 / rate)
    window = np.hanning(size)
    window_acf = np.fft.irfft(np.abs(np.fft.rfft(window, fft_size)) ** 2)
    lags = int(rate / 90.0)
    bands = np.empty((count, TRACKS))
    # ITU-R BS.1770 weighting: +4 dB above about 1.5 kHz, nothing below 40 Hz.
    weight = (1.0 + 1.51 * frequency**4 / (frequency**4 + 1500.0**4)) * (frequency > 40.0)
    correlation = np.empty((count, lags), np.float32)
    voiced_band = (frequency > 60.0) & (frequency < 5000.0)
    for begin in range(0, count, 512):
        frames = padded[starts[begin : begin + 512, None] + np.arange(size)]
        frames = (frames - frames.mean(axis=1, keepdims=True)) * window
        power = np.abs(np.fft.rfft(frames, fft_size)) ** 2
        for index, (low, high) in enumerate(BANDS):
            inside = (frequency >= low) & (frequency < high)
            bands[begin : begin + 512, index] = power[:, inside].sum(axis=1) / (fft_size * size)
        bands[begin : begin + 512, LOUDNESS] = (power * weight).sum(axis=1) / (fft_size * size)
        acf = np.fft.irfft(power * voiced_band)[:, :lags]
        acf = acf / (acf[:, :1] + 1e-12) / (window_acf[:lags] / window_acf[0])
        correlation[begin : begin + 512] = acf
    short = int(ONSET_S * rate)
    energy = np.concatenate([[0.0], np.cumsum(padded**2)])
    middle = starts + size // 2
    bands[:, ONSET] = (energy[middle + short // 2] - energy[middle - short // 2]) / short
    voice = correlation[:, int(rate / 700.0) : int(rate / 120.0)].max(axis=1)
    return Features(10.0 * np.log10(bands + 1e-9), np.clip(voice, 0.0, 1.0), correlation)


def at(track: np.ndarray, times_ms: np.ndarray) -> np.ndarray:
    return track[np.clip(np.round(times_ms / (HOP_S * 1000.0)).astype(int), 0, len(track) - 1)]


def vowel_level(track: np.ndarray) -> float:
    """Loudness of the loud part of a stretch, in dB."""
    if len(track) == 0:
        return FLOOR_DB
    loud = track[track > track.max() - 10.0]
    return float(10.0 * np.log10(np.mean(10.0 ** (loud / 10.0))))


def spread(track: np.ndarray, largest: bool) -> np.ndarray:
    padded = np.pad(track, SLACK, mode="edge")
    view = np.lib.stride_tricks.sliding_window_view(padded, 2 * SLACK + 1)
    return view.max(axis=1) if largest else view.min(axis=1)


def runs(mask: np.ndarray, minimum_ms: float = MINIMUM_MS) -> list[tuple[int, int]]:
    edges = np.flatnonzero(np.diff(np.concatenate([[0], mask.astype(int), [0]])))
    joined: list[tuple[int, int]] = []
    for begin, end in zip(edges[::2], edges[1::2]):
        if joined and begin - joined[-1][1] <= 2:
            joined[-1] = (joined[-1][0], end)
        else:
            joined.append((begin, end))
    return [(b, e) for b, e in joined if (e - b) * HOP_S * 1000.0 >= minimum_ms]


class Reference:
    """What the recordings contain at every frame of the song, vowels at 0 dB."""

    def __init__(self, ust: Path, voicebank: Path, frames: int) -> None:
        tempo, _, fields = parse_ust(ust)
        bank = Voicebank(parse_oto(voicebank), parse_prefix_map(voicebank))
        self.placed, _, _ = place_notes(fields, tempo, bank)
        self.pitch = SongPitch([n.note for n in self.placed], None, [n.preutterance_ms for n in self.placed])
        power = np.full((frames, TRACKS), 10.0 ** (FLOOR_DB / 10.0))
        self.voice = np.zeros(frames)
        self.owner = np.full(frames, -1)
        # Loudness next to the vowel of the same note, consonants included.
        self.beside_vowel = np.zeros(len(self.owner))
        strongest = np.zeros(frames)
        time = np.arange(frames) * HOP_S * 1000.0
        samples: dict[Path, Features] = {}
        for index, note in enumerate(self.placed):
            following = self.placed[index + 1] if index + 1 < len(self.placed) else None
            timing = note_timing(note, following, True)
            entry = note.entry
            if entry.wav not in samples:
                rate, data = read(entry.wav)
                samples[entry.wav] = analyze(data, rate)
            raw = samples[entry.wav]
            total = len(raw.voice) * HOP_S * 1000.0
            stop = timing.offset_ms - timing.cutoff_ms if timing.cutoff_ms < 0.0 else total - timing.cutoff_ms
            inside = np.flatnonzero((time >= timing.position_ms) & (time < timing.position_ms + timing.length_ms))
            if len(inside) == 0:
                continue
            buffer = time[inside] - timing.position_ms + timing.skip_ms
            rate_fixed = note.consonant_rate
            fixed_out = timing.fixed_ms * rate_fixed
            stretch = (stop - timing.offset_ms - timing.fixed_ms) / max(1.0, timing.required_ms - fixed_out)
            source = np.where(
                buffer < fixed_out,
                buffer / rate_fixed,
                timing.fixed_ms + (buffer - fixed_out) * min(1.0, max(0.0, stretch)),
            ) + timing.offset_ms

            # The head of a VCV sample is the previous vowel, the rest the own one.
            def span(begin_ms: float, end_ms: float) -> np.ndarray:
                begin = int(begin_ms / HOP_S / 1000.0)
                return raw.bands[begin : max(int(end_ms / HOP_S / 1000.0), begin + 4), LOUDNESS]

            start = timing.offset_ms + timing.fixed_requested_ms
            own = vowel_level(span(entry.offset + entry.preutter + 30.0, max(start + 60.0, min(stop, start + 200.0))))
            head = vowel_level(span(timing.offset_ms, timing.offset_ms + 0.4 * timing.fixed_requested_ms))
            if entry.base.endswith("ん"):
                own += NASAL_DB
            # Breaths and endings ("o R") belong to the vowel before them.
            if breath_alias(note.note.lyric) is not None or entry.base.endswith(" R"):
                own = head
            elif entry.alias.split()[0] not in tuple("aiueonN") or head < own - 25.0:
                head = own
            ramp = np.clip(
                (source - timing.offset_ms - 0.4 * timing.fixed_requested_ms) / max(1.0, 0.6 * timing.fixed_requested_ms),
                0.0, 1.0,
            )
            gain = -(head + (own - head) * ramp)
            fade_in = max(15.0, note.overlap_ms)
            next_overlap = following.overlap_ms if following is not None else 0.0
            fade_out = max(35.0, next_overlap) if timing.length_ms > 60.0 else 15.0
            local = time[inside] - timing.position_ms
            envelope = np.clip(np.minimum(local / fade_in, (timing.length_ms - local) / fade_out), 1e-3, 1.0)
            gain = gain + 20.0 * np.log10(envelope)
            level = 10.0 ** ((at(raw.bands, source) + gain[:, None]) / 10.0)
            power[inside] += level
            better = level[:, 0] > strongest[inside]
            strongest[inside] = np.maximum(strongest[inside], level[:, 0])
            self.voice[inside] = np.where(better, at(raw.voice, source), self.voice[inside])
            self.owner[inside] = np.where(better, index, self.owner[inside])
            beside_vowel = at(raw.bands, source)[:, LOUDNESS] - own + 20.0 * np.log10(envelope)
            self.beside_vowel[inside] = np.where(better, beside_vowel, self.beside_vowel[inside])
        self.bands = 10.0 * np.log10(power)

    def clean_glide(self, rate: int, count: int) -> np.ndarray:
        """Periodicity of a steady synthetic voice on the pitch curve of the song."""
        step = 64
        times = np.arange(0, count, step) * 1000.0 / rate
        semitones = np.empty(len(times))
        owner = 0
        for position, time in enumerate(times):
            frame = min(len(self.owner) - 1, int(time / HOP_S / 1000.0))
            owner = int(self.owner[frame]) if self.owner[frame] >= 0 else owner
            semitones[position] = self.pitch.value(owner, float(time)) / 10.0
        hertz = np.interp(np.arange(count), np.arange(0, count, step), 440.0 * 2.0 ** ((semitones - 69.0) / 12.0))
        phase = 2.0 * np.pi * np.cumsum(hertz) / rate
        # Bright vowels repeat least well in a glide, so all harmonics are equal.
        voice = analyze(sum(0.03 * np.sin(k * phase) for k in range(1, 15)), rate).voice
        return np.pad(voice, (0, max(0, len(self.owner) - len(voice))), mode="edge")[: len(self.owner)]


def check(render: Path, ust: Path, voicebank: Path) -> tuple[list[dict[str, object]], dict[str, float]]:
    rate, data = read(render)
    actual = analyze(data, rate)
    frames = len(actual.voice)
    reference = Reference(ust, voicebank, frames)
    expected = reference.bands

    # The song's vowels define 0 dB, and each band its usual color.
    steady = (expected[:, LOUDNESS] > -4.0) & (reference.voice > 0.8)
    if not steady.any():
        raise SystemExit("no steady vowels found; does the UST match the render?")
    level = actual.bands - np.median(actual.bands[steady] - expected[steady], axis=0)
    # Loudness above the threshold of attention, whichever band carries it.
    color = float(np.median(expected[steady, 1] - expected[steady, 0]))
    faults: list[dict[str, object]] = []

    def report(kind: str, mask: np.ndarray, amount: np.ndarray, unit: str, minimum_ms: float = MINIMUM_MS) -> None:
        for begin, end in runs(mask, minimum_ms):
            owner = reference.owner[(begin + end) // 2]
            faults.append({
                "kind": kind,
                "start_s": round(float(begin * HOP_S), 3),
                "end_s": round(float(end * HOP_S), 3),
                "amount": round(float(np.max(amount[begin:end])), 1),
                "unit": unit,
                "lyric": reference.placed[owner].note.lyric if owner >= 0 else "-",
            })

    # A fast glide repeats less well even in a clean voice.
    glide = reference.clean_glide(rate, len(data))
    audible = level[:, 0] > AUDIBLE_DB
    hiss_audible = level[:, 1] > AUDIBLE_DB
    over = level - np.stack([spread(expected[:, band], True) for band in range(TRACKS)], axis=1)
    under = np.stack([spread(expected[:, band], False) for band in range(TRACKS)], axis=1) - level
    # A soft breath in a rest is no fault, even if the song does not write it.
    rest = spread(expected[:, LOUDNESS], True) < -40.0
    soft = rest & (actual.voice < 0.5) & (level[:, LOUDNESS] < SOFT_DB)
    audible &= ~soft
    hiss_audible &= ~soft
    report("extra", audible & (over[:, 0] > EXTRA_DB[0]), over[:, 0], "dB")
    report("extra", hiss_audible & (over[:, 1] > EXTRA_DB[1]), over[:, 1], "dB hiss")
    report("missing", (spread(expected[:, 0], False) > -12.0) & (under[:, 0] > MISSING_DB), under[:, 0], "dB")

    # Both the render and the recording, cut off where nothing is heard.
    onset = np.maximum(level[:, ONSET], -35.0)
    natural = np.maximum(expected[:, ONSET], -35.0)
    rise = np.concatenate([onset[2:] - onset[:-2], [0.0, 0.0]])
    natural_rise = spread(np.concatenate([natural[2:] - natural[:-2], [0.0, 0.0]]), True)
    pops = (rise > POP_DB[0]) & (rise - natural_rise > POP_DB[1]) & (np.roll(onset, -2) > -22.0)
    # Below about 170 Hz the short windows see single pulses of the voice. They
    # are no onsets when the voice is just as loud before and after.
    before = np.concatenate([np.full(4, FLOOR_DB), level[:-4, 0]])
    after = np.concatenate([level[4:, 0], np.full(4, FLOOR_DB)])
    low_lags = actual.correlation[:, int(rate / 170.0) :].max(axis=1)
    pops &= ~((low_lags > 0.7) & (np.abs(after - before) < 6.0))
    report("pop", pops, rise, "dB in 10 ms", 0.0)

    heard = level[:, 0] > AUDIBLE_DB - 3.0
    more_voice = actual.voice - spread(reference.voice, True)
    report("buzz", heard & (actual.voice > 0.55) & (more_voice > 0.25), more_voice, "periodicity")
    less_voice = np.minimum(spread(reference.voice, False), spread(glide, False)) - actual.voice
    report("rough", audible & (less_voice > 0.35) & (level[:, 0] > -15.0), less_voice, "periodicity")

    # The waveform should repeat at the pitch the song asks for.
    target = np.zeros(frames)
    match = np.ones(frames)
    away = np.zeros(frames)
    for frame in np.flatnonzero(heard & (actual.voice > 0.7) & (reference.owner >= 0)):
        semitones = reference.pitch.value(int(reference.owner[frame]), frame * HOP_S * 1000.0) / 10.0
        target[frame] = 440.0 * 2.0 ** ((semitones - 69.0) / 12.0)
        curve = actual.correlation[frame]
        low = int(rate / (target[frame] * 1.06))
        high = int(math.ceil(rate / (target[frame] / 1.06))) + 1
        match[frame] = curve[low:high].max()
        first, last = int(rate / 1000.0), int(rate / 120.0)
        best = first + int(np.argmax(curve[first:last]))
        away[frame] = abs(12.0 * math.log2(rate / best / target[frame]))
    report("pitch", (target > 0.0) & (actual.voice - match > 0.2), away, "semitones")

    # Vowel level per note against its neighbours.
    levels: list[tuple[int, float, int, int]] = []
    for index, note in enumerate(reference.placed):
        mask = (reference.owner == index) & (expected[:, LOUDNESS] > -6.0 - NASAL_DB) & (reference.voice > 0.7)
        begin = int(note.start_ms / 1000.0 / HOP_S)
        mask[:begin] = False
        where = np.flatnonzero(mask)
        if len(where) >= 6:
            levels.append((index, float(np.median(level[where, LOUDNESS])), int(where[0]), int(where[-1])))
    for position, (index, value, begin, end) in enumerate(levels):
        around = [levels[i][1] for i in range(max(0, position - 3), min(len(levels), position + 4)) if i != position]
        if not around:
            continue
        usual = float(np.median(around))
        # Short notes hold little more than the onset of their vowel, and a
        # nasal is quiet; the recording tells how much of that is natural.
        natural = usual + min(0.0, float(np.median(reference.beside_vowel[begin : end + 1])))
        if value > usual + LEVEL_DB or value < natural - LEVEL_DB:
            faults.append({
                "kind": "level",
                "start_s": round(float(begin * HOP_S), 3),
                "end_s": round(float(end * HOP_S), 3),
                "amount": round(value - usual, 1),
                "unit": "dB",
                "lyric": reference.placed[index].note.lyric,
            })
    faults.sort(key=lambda fault: fault["start_s"])
    values = np.array([entry[1] for entry in levels])
    summary = {
        "faults": len(faults),
        "fault_ms": round(sum((f["end_s"] - f["start_s"]) * 1000.0 for f in faults if f["kind"] != "level")),
        "vowel_level_sd_db": round(float(values.std()), 2) if len(values) else 0.0,
        "vowel_step_mean_db": round(float(np.abs(np.diff(values)).mean()), 2) if len(values) > 1 else 0.0,
        "color_db": round(color, 1),
    }
    return faults, summary


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ust", type=Path, required=True)
    parser.add_argument("--voicebank", type=Path, required=True)
    parser.add_argument("--json", type=Path, help="write the full report")
    parser.add_argument("--sidecar", action="store_true", help="write <render>.check.json for review/server.py")
    parser.add_argument("renders", type=Path, nargs="+")
    options = parser.parse_args()
    tempo, _, fields = parse_ust(options.ust)
    notes = [
        {"lyric": note.lyric, "start_s": round(note.start_ms / 1000.0, 3), "end_s": round(note.end_ms / 1000.0, 3)}
        for note in timed_notes(fields, tempo)
    ]
    report = {}
    for render in options.renders:
        faults, summary = check(render, options.ust, options.voicebank)
        report[str(render)] = {"summary": summary, "faults": faults}
        if options.sidecar:
            sidecar = {"notes": notes, "faults": faults}
            render.with_suffix(".check.json").write_text(json.dumps(sidecar, ensure_ascii=False), encoding="utf-8")
        print(f"{render}: {summary}")
        for fault in faults:
            print("  {start_s:7.3f}-{end_s:.3f}s  {kind:8} {amount:6} {unit}  [{lyric}]".format(**fault))
    if options.json:
        options.json.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    return 1 if any(entry["faults"] for entry in report.values()) else 0


if __name__ == "__main__":
    raise SystemExit(main())
