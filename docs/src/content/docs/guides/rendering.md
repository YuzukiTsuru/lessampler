---
title: "Rendering a UST"
description: "The wavtool mode, the UST host, placement and envelopes."
---

`test/utau-cli/render_ust.py` is a small UTAU host for testing the binary with whole songs, similar to utau-cli; the code is the `test/utau-cli/lessampler_host` package. It reads a `.ust`, selects the closest `oto.ini` entry for each note, invokes `lessampler` once per note (`--jobs` in parallel; `--cache <folder>` keeps rendered notes, so an edited song renders only its changes), and assembles the buffers with the same binary in wavtool mode.

## Wavtool mode

`lessampler` is both the resampler and the concatenation host. A UTAU resampler call passes at most 13 positional arguments; the classic wavtool protocol passes exactly 15, so the binary selects wavtool mode from the argument count. A plan file selects the batch mode explicitly:

```text
lessampler <out.wav> <in.wav> <skip_ms> <length_ms>
           <p1> <p2> <p3> <v1> <v2> <v3> <v4> <overlap> <p4> <p5> <v5>
lessampler --plan plan.toml
```

Wavtool mode does not load `lessampler.less`, so a broken analysis configuration cannot stop a UTAU host from concatenating. The host places each rendered note at `note_start - preutterance`, applies the UST envelope over the used segment, and mixes overlapping tails with a seek-back. A note after a rest whose `Envelope` is missing or starts with the stock 5 ms of UTAU (`0,5,...`) fades in over its overlap, because CV samples often still hold the end of another vowel there. It honours UST `Velocity`, `PreUtterance`/`VoiceOverlap`, `prefix.map` pitch folders, the oto cutoff, and velocity-dependent preutterance adjustment. The batch plan places segments on an absolute timeline and mixes once in `double`, avoiding repeated 16-bit read-modify-write passes.

The envelope is piecewise linear:

```
0 → p1 → p1+p2 → p1+p2+p5 → L-p4-p3 → L-p4 → L
0 → v1 → v2     → v5        → v3       → v4    → 0
```

`%` in a UST envelope is the overlap placeholder. PBM pitch-bend shapes are applied, and a curve that follows a sung note starts at that note's pitch. UST `VBR` vibrato is applied on the note tail; plain long notes receive automatic vibrato and adjacent plain notes receive automatic portamento unless disabled. See [Expression and voice color](expression.md).

## Smooth joins

By default the host asks for smooth joins between notes that directly follow each other. The plan carries this as two optional fields; a plan without them renders with the classic overlap:

```toml
join = "smooth"        # default "classic"

[[notes]]
input = "note-0001.wav"
position_ms = 440.0
length_ms = 590.0
connected = true       # touches the previous note
```

For each connected pair with a positive overlap:

1. **Matched crossfade.** One fade over the whole overlap replaces the release of the outgoing envelope and the attack of the incoming one. Levels inside the note stay.
2. **Phase alignment.** When both sides are voiced, the incoming waveform moves by at most half a pitch period to match the outgoing one. The note keeps its position, so timing does not drift.
3. **Fade law.** With $r$ rising from 0 to 1 and $\rho$ the correlation of the two sides, the gains are $r$ and $1-r$ divided by $\sqrt{r^2+(1-r)^2+2\rho r(1-r)}$: equal gain for matching waveforms, equal power for unrelated ones.
4. **Level glide.** For voiced joins the level difference, limited to 6 dB, is split between the notes and returns to each note's own level within 120 ms.

Overlaps from 0 to 15 ms are extended to 15 ms by holding the outgoing note. Negative overlaps are deliberate gaps before plosives and are left alone, and notes next to a rest keep their full envelope. `--feature` uses the crossfade and the level glide; phase does not apply to mel frames. `--join classic` restores the plain envelope overlap.

## Host usage

If `data/` contains a UST archive and a voicebank archive:

```bash
./scripts/render_data.sh
# output: build/data-render/main.wav

LESSAMPLER_FEATURE=1 ./scripts/render_data.sh   # feature-level neural assembly
LESSAMPLER_POLISH=1 ./scripts/render_data.sh    # wavtool mix + whole-song polish
```

Or point the host at extracted files:

```bash
python3 test/utau-cli/render_ust.py \
  --ust path/to/song.ust \
  --voicebank path/to/voicebank \
  --output build/song.wav \
  --lessampler build/max-gcc/bin/lessampler \
  --polish
```

`--wavtool` overrides the concatenation binary and defaults to the `--lessampler` binary. `--polish` adds whole-song neural resynthesis and keeps the raw mix as `<output>-mix.wav`. `--feature` instead assembles per-note mel/F0 features and runs the vocoder once; it is mutually exclusive with `--polish`. Without either, the wavtool overlap is the final stage.

`--master` selects the final tone and level preset: `none`, `natural` (limiter only), `warm` (default), or `power`. Names are case-insensitive and the preset factory validates them; an invalid `master` in a plan fails at parse time. The warm chain adds a 40 Hz high-pass, a presence peak, body for thin voices, gentle compression, parallel saturation, and a -1 dBFS look-ahead limiter. Use `--master none` to compare against the old raw mix.

Body is measured, not fixed. The chain compares the energy from 1 to 5 kHz with the energy below 1 kHz in the loud parts of the whole song, and lifts everything below about 700 Hz until the difference reaches -3 dB (`warm`, at most 6 dB of lift) or -4 dB (`power`, at most 9 dB). A voice that is already full enough is left alone. The recordings decide how thin a voice is: a bright microphone, or notes sung well above the recorded pitch, leave little energy in the lowest harmonics.

`--expression <file.toml>` configures automatic vibrato and portamento and the breath level. `--auto-vibrato`/`--auto-portamento` and their `--no-...` forms override the file or built-in defaults. The features only fill gaps: an explicit UST `VBR`, `PBS`/`PBW`/`PBY`, or breath marker always wins. Voice color travels in UST `Flags` through `[style]` in `lessampler.less` or `<voicebank>/lessvoice.less`; see [Expression and voice color](expression.md).

`lessampler --f0 <in.wav> <out.csv>` exports the selected F0 estimator's track as `time_ms,f0_hz` for external analysis; `[f0] estimator` and `[audio_model] backend` control which estimator `auto` resolves to.

## Limitations

- Explicit breath notes (`息`, `吸`, `吐`, `・`, `breath`, or an alias lyric containing `R息`/`R吐`) are rendered from a matching breath alias when one exists; a voicebank without a breath sample gets synthesized filtered noise.
- PBM pitch-bend shapes are applied, and a curve that follows a sung note starts at that note's pitch. UST `VBR` vibrato is applied on the note tail; automatic vibrato and portamento are enabled by default but skip notes with explicit UST curves.
- `--feature` and `--polish` re-estimate features from the note WAVs. Per-note voice color is baked into those WAVs but may be weakened by the re-render.
- A fixed/consonant region longer than the wavtool segment is capped to keep at least 30 ms of vowel; the host prints a warning for each capped note.
- Smooth joins cover adjacent notes of the UST host. The classic 15-argument protocol sees one note at a time and keeps the plain envelope overlap.
- With `--feature`, a large downward leap can still dip at the join.
- Note leveling brings every vowel to a common loudness, so dynamics come from [phrase dynamics](expression.md#phrase-dynamics), UST `Intensity` and envelopes, not from the voicebank.
- Whole-song inference holds the full timeline in memory; very long songs need chunking and crossfading.
