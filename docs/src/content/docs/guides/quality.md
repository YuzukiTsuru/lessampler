---
title: "Quality evaluation"
description: "SingMOS-Pro and objective metrics with a versioned JSON report."
---

`test/quality/evaluate.py` is the standardized evaluation entry point. It reports SingMOS-Pro MOS and objective metrics for one or more renders in a versioned JSON document.

## Protocol

- MOS model: SingMOS-Pro `South-Twilight/SingMOS:v1.1.2`, `singmos_pro`.
- Input to the MOS model: mono, 16 kHz. Chunks are 10 s; chunks with RMS below 0.001 are dropped so rests do not dominate. The report gives the mean, p10 and minimum over the remaining chunks.
- Objective metrics: F0 MAE, median error, gross pitch error and VUV error against the UST note/PBS/PBY target; note-boundary seam dips; level and timbre continuity at joins; longest silence; peak and RMS level.
- The report schema is versioned (`schema_version: 1`). The model version, chunk length and silence gate are written into the report.

The F0 target is the pitch curve the host renders (`SongPitch` in `test/utau-cli/lessampler_host/pitch.py`), including automatic vibrato and portamento. Inside a preutterance or overlap two notes can sound at once; a single F0 estimate can match only one of them. Read GPE and VUV together with the seam metric instead of treating them as a per-note score. The target CSV is produced by `lessampler --f0`, so it follows `[f0] estimator`; keep the same estimator when comparing renders, otherwise the target and the render may use different detectors.

`seams.joins` covers notes that directly follow each other, from 160 ms before to 60 ms after the note start. `dip_db` and `bump_db` are the largest fall below and rise above the line between the levels on both sides; `spectral_jump_db` is the largest change of the band spectrum over 12 ms. The values are medians over all joins, with the worst dip and bump listed separately. A change of vowel or a consonant also counts, so compare renders of the same song rather than reading the numbers alone.

Breath markers and rests are excluded from the F0 and seam targets. If a render uses a non-default `expression.toml`, the evaluator still assumes the built-in defaults; evaluate with the default expression file or compare renders that use the same settings.

## Setup

The objective metrics need only the Python standard library. For MOS:

```bash
./test/quality/setup_singmos.sh
```

The script creates `build/quality-venv` with CPU PyTorch 2.5.1, torchaudio, s3prl, librosa and soundfile, then downloads the SingMOS weights. The weights are non-commercial and are not bundled with lessampler.

## Run

```bash
python3 test/quality/evaluate.py \
  --ust "xxx.ust" \
  --lessampler build/max-gcc/bin/lessampler \
  --mos singmos \
  --json build/quality/report.json \
  data/render/main-wavtool.wav \
  data/render/main-feature.wav
```

`--mos` defaults to `none`, which produces the objective metrics without torch. `--min-mos` makes the command exit with status 2 when a file scores below the threshold. WAV input must be 16-bit PCM, which is what `lessampler` writes.

## CTest

`QualityEvaluationTest` runs the objective path on the repository fixture and is registered whenever CMake finds Python 3:

```bash
ctest --preset max-gcc -L evaluation --output-on-failure
```

The real MOS test is opt-in because it needs the SingMOS environment:

```bash
cmake --preset max-gcc \
  -DLESSAMPLER_ENABLE_SINGMOS_TESTS=ON \
  -DLESSAMPLER_SINGMOS_PYTHON="$PWD/build/quality-venv/bin/python"
cmake --build --preset max-gcc -j
ctest --preset max-gcc -L evaluation --output-on-failure
```

## JSON report

```json
{
  "schema_version": 1,
  "parameters": {
    "ust": "song.ust",
    "lessampler": "build/max-gcc/bin/lessampler",
    "mos_backend": "singmos",
    "singmos_model": "South-Twilight/SingMOS:v1.1.2",
    "chunk_seconds": 10.0,
    "min_chunk_rms": 0.001,
    "f0_margin_ms": 30.0,
    "min_mos": null
  },
  "files": [
    {
      "path": "main.wav",
      "duration_s": 244.964,
      "sample_rate": 44100,
      "channels": 1,
      "peak_dbfs": -0.4,
      "rms_dbfs": -17.9,
      "f0": {
        "frames": 40211,
        "mae_cents": 13.7,
        "median_cents": 6.1,
        "gpe": 0.114,
        "vuv": 0.02
      },
      "seams": {
        "dips": 9,
        "evaluated": 675,
        "median": 0.97,
        "longest_silence_ms": 250.0
      },
      "mos": {
        "backend": "singmos",
        "model": "South-Twilight/SingMOS:v1.1.2",
        "mean": 3.12,
        "p10": 2.8,
        "min": 2.4,
        "chunks": 24
      }
    }
  ]
}
```

`f0`, `seams` and `mos` are `null` when the matching input was not requested. With `--min-mos`, each MOS block also contains `passed`.

## Finding faults

`test/quality/check_artifacts.py` points at audible faults instead of scoring the song. It works out which part of which recording should sound at every 5 ms and compares the render with it:

```bash
python test/quality/check_artifacts.py --ust song.ust --voicebank path/to/bank render.wav
```

| Fault | Meaning |
| --- | --- |
| `pop` | a sudden onset the recording does not have |
| `extra`, `missing` | a sound much louder or quieter than in the recording |
| `buzz` | voice where the recording has breath, a consonant or silence |
| `rough` | noise where the recording has clear voice |
| `pitch` | voice away from the pitch of the UST |
| `level` | a vowel at least 6 dB away from its neighbours |

Use it on a `--master none` render; a preset that changes the tone makes low hums and nasal onsets look too loud next to the recordings. It needs numpy, prints the time and lyric of every fault, and exits with 1 when it finds any. It cannot judge the timbre of a voicebank or how expressive the singing is.

A `level` fault also allows for how quiet the recording itself is there, with 6 dB for the nasal `ん`, and a soft unvoiced breath in a rest is not reported.

## Sounds a neural polish lost

`test/quality/check_polish.py` compares a polished song with the mix it was made from (`<output>-mix.wav` of `render_ust.py --polish`) and lists the notes that lost a consonant or turned from voice into noise:

```bash
python test/quality/check_polish.py --ust song.ust --voicebank path/to/bank out-mix.wav out.wav
```

It needs numpy too, and exits with 1 when a note is hit.

## Editing and comparing in the browser

`test/lessutau` is a small piano-roll editor for these tests. It edits notes, pitch curves and parameters of a UST, renders the song or a selected range, switches between the WORLD render and the polishes while they play, and shows the results of both checks on the notes. See `test/lessutau/README.md`.

## Marking faults by ear

`test/quality/review/server.py` shows renders in the browser, with their lyrics and the faults found above, and lets you mark more:

```bash
python test/quality/check_artifacts.py --sidecar --ust song.ust --voicebank path/to/bank renders/song.wav
python test/quality/review/server.py renders
```

Open the printed address. The page is reachable from this computer only; marks are saved in `renders/marks.json`.

## Limits

- SingMOS is an automatic proxy for subjective MOS, not a replacement for a listening panel.
- The F0 target is ambiguous inside overlaps, as described above.
- MOS runs on the whole render in 10 s chunks; very long songs are not streamed.
- The CTest fixture is a short voice sample. Use full `data/` renders for quality tracking.
