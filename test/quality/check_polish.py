#!/usr/bin/env python3
"""List the sounds a neural polish lost, by comparing it with the mix it was made from.

A note counts as hit when

  lost   a band that was clearly heard in the mix is 10 dB weaker (consonants)
  voice  a voiced part of the mix became noise

Needs numpy. Exits with 1 when a note is hit.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "utau-cli"))

from check_artifacts import analyze, read  # noqa: E402
from lessampler_host.oto import parse_oto, parse_prefix_map  # noqa: E402
from lessampler_host.render import Voicebank, place_notes  # noqa: E402
from lessampler_host.ust import parse_ust  # noqa: E402

HOP_S = 0.005
WINDOW_S = 0.012
BANDS = ((80.0, 1000.0), (1000.0, 3000.0), (3000.0, 6000.0), (6000.0, 11000.0))
AUDIBLE_DB = np.array([30.0, 34.0, 38.0, 40.0])  # below the vowels
DOMINANT_DB = 15.0  # a band this far below the strongest one is masked
LOST_DB = 10.0
SLACK = 2  # frames of timing tolerance
VOICED, UNVOICED = 0.8, 0.5
LOST_MS, UNVOICED_MS = 20, 25


def band_levels(samples: np.ndarray, rate: int) -> np.ndarray:
    size = int(WINDOW_S * rate)
    frames = int(len(samples) / rate / HOP_S)
    padded = np.pad(samples, (size // 2, size))
    starts = (np.arange(frames) * HOP_S * rate).astype(int)
    frequencies = np.fft.rfftfreq(1024, 1.0 / rate)
    picks = [(frequencies >= low) & (frequencies < high) for low, high in BANDS]
    window = np.hanning(size)
    parts = []
    for first in range(0, frames, 1000):
        pieces = padded[starts[first : first + 1000, None] + np.arange(size)] * window
        power = np.abs(np.fft.rfft(pieces, 1024)) ** 2 / size
        parts.append(np.stack([power[:, pick].sum(1) for pick in picks], 1))
    return 10.0 * np.log10(np.concatenate(parts) + 1e-9)


def lost_frames(mix: np.ndarray, polished: np.ndarray, rate: int) -> tuple[np.ndarray, np.ndarray]:
    """Frames that lost a band, and frames that lost their voice."""
    before, after = band_levels(mix, rate), band_levels(polished, rate)
    voice_before, voice_after = analyze(mix, rate).voice, analyze(polished, rate).voice
    count = min(len(before), len(after), len(voice_before), len(voice_after))
    before, after = before[:count], after[:count]
    low = before[:, 0]
    loud = low > np.percentile(low, 60)
    # A polish may change the tone of the whole song.
    after = after - np.median(after[loud] - before[loud], 0)
    padded = np.pad(after, ((SLACK, SLACK), (0, 0)), mode="edge")
    nearby = np.lib.stride_tricks.sliding_window_view(padded, 2 * SLACK + 1, axis=0).max(-1)
    top = np.percentile(low, 90)
    heard = (before > top - AUDIBLE_DB) & (before > before.max(1, keepdims=True) - DOMINANT_DB)
    lost = (heard & (nearby - before < -LOST_DB)).any(1)
    unvoiced = (voice_before[:count] > VOICED) & (voice_after[:count] < UNVOICED) & (low > top - 25.0)
    return lost, unvoiced


def check(mix: Path, polished: Path, ust: Path, voicebank: Path, offset_s: float = 0.0) -> list[dict[str, object]]:
    """offset_s is the song time at which both files start."""
    tempo, _, notes = parse_ust(ust)
    placed, _, _ = place_notes(notes, tempo, Voicebank(parse_oto(voicebank), parse_prefix_map(voicebank)))
    rate, before = read(mix)
    other, after = read(polished)
    if other != rate:
        raise SystemExit(f"{polished} has another sample rate than {mix}")
    lost, unvoiced = lost_frames(before, after, rate)
    hits = []
    for note in placed:
        first = round(((note.start_ms - note.preutterance_ms) / 1000.0 - offset_s) / HOP_S)
        last = round((note.end_ms / 1000.0 - offset_s) / HOP_S)
        if first < 0 or last > len(lost) or last - first < 4:
            continue
        lost_ms = int(lost[first:last].sum() * HOP_S * 1000)
        unvoiced_ms = int(unvoiced[first:last].sum() * HOP_S * 1000)
        if lost_ms >= LOST_MS or unvoiced_ms >= UNVOICED_MS:
            hits.append(
                {
                    "start_s": round(first * HOP_S + offset_s, 3),
                    "end_s": round(last * HOP_S + offset_s, 3),
                    "lyric": note.entry.alias,
                    "lost_ms": lost_ms,
                    "unvoiced_ms": unvoiced_ms,
                }
            )
    return hits


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ust", type=Path, required=True)
    parser.add_argument("--voicebank", type=Path, required=True)
    parser.add_argument("--offset", type=float, default=0.0, help="song time in seconds at which the files start")
    parser.add_argument("--json", type=Path, help="write the notes that were hit")
    parser.add_argument("mix", type=Path)
    parser.add_argument("polished", type=Path)
    options = parser.parse_args()
    hits = check(options.mix, options.polished, options.ust, options.voicebank, options.offset)
    print(f"{options.polished}: {len(hits)} notes lost sound")
    for hit in hits:
        print("  {start_s:7.3f}-{end_s:.3f}s  lost {lost_ms} ms, unvoiced {unvoiced_ms} ms  [{lyric}]".format(**hit))
    if options.json:
        options.json.write_text(json.dumps(hits, ensure_ascii=False), encoding="utf-8")
    return 1 if hits else 0


if __name__ == "__main__":
    raise SystemExit(main())
