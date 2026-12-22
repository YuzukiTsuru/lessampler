# Architecture

lessampler is split into layers with a single dependency direction. A layer
may depend on the layers below it, never on the layers above it.

```
App ──> Host, Engine
Engine     ──> Synthesis
Host       ──> Synthesis (NoteParams), Assembly
Synthesis  ──> Assembly, Pitch
Pitch      ──> Inference (optional), Config
Assembly   ──> Audio
Config, Audio, Inference ──> Core
Core       ──> C++ standard library
```

`Host/Resampler` implements the resampler side of the UTAU protocol;
`Host/Wavtool` implements the concatenation side. Both are edge adapters;
neither is used by the engine or by analysis/synthesis code.

## Source tree

```
src/
  App/                 main, command-line parsing, banner
    Commands/          one function per mode
  Assembly/            UST envelope, timeline note, join planner, mixer
  Audio/               buffers, WAV I/O, lazy SampleSource, resampling, levels,
                       peak normalizer, note leveler
    Dsp/               FFT, noise reduction, filters, dynamics, de-click,
                       growl, master chain
  Config/              Config value type, reader, writer, legacy INI, loader,
                       voicebank resolver, algorithm kinds
  Core/                Matrix, logging, timing, errors, text, units, binary I/O,
                       fingerprints, VoiceStyle
  Engine/              RenderEngine, analysis LRU, voicebank modeler
  Host/Resampler/      UTAU arguments, note names, pitch bend, NoteParams builder
  Host/Wavtool/        classic wavtool protocol, plan parser
  Inference/           ONNX Runtime environment and model cache
  Pitch/               F0 track, F0 repair, estimator interface and factory
    World/ Llsm/ Rmvpe/
  Synthesis/           vocoder interface, NoteParams, UTAU time map, song renderer
    World/             WORLD analyzer, transform, synthesizer, cache
    Neural/            ONNX vocoder, frontends, mel, polish, feature assembly
    Llsm/              LLSM backend, layer-1 cache, compatibility header
scripts/                 command-line entry points
test/                    unit/, integration/, python/, quality/
  utau-cli/              UST host used to test the binary with whole songs
```

Each folder with sources is one CMake target of the same name.

## Engine flow

```
SampleSource
   │  (header now, PCM lazily)
   ▼
ConfigResolver ──> effective Config (global + lessvoice.less)
   ▼
VocoderBackend::Prepare
   │  disk cache hit  -> Analysis (no decode, no cleanup)
   │  disk cache miss -> decode PCM, analyze, save cache
   ▼
in-memory LRU of AnalysisPtr  (note-independent; reused by later notes)
   ▼
VocoderBackend::Synthesize (note-dependent; clear/cry applied here)
   ▼
GrowlShaper            (note-dependent; backend independent)
   ▼
Declick
   ▼
LevelNote              (loudness of the note's own vowel)
   ▼
AudioBuffer
```

The backend contract separates the cacheable and per-note operations:

```cpp
AnalysisPtr Prepare(const AnalysisRequest &);       // cacheable per sample
AudioBuffer Synthesize(const SynthesisRequest &);  // per note
```

`Analysis` is an opaque shared handle. The engine never inspects
backend-specific data, so adding a backend does not change the engine.

## Selection factories

Four axes have small per-module factories: vocoder backend, F0 estimator,
neural vocoder preset, and master preset. Each has a kind enum/parser, a
`Create...` function, and an `Available...` list; there is no generic registry.
F0 is the only axis with `auto`, resolved against the selected backend before
the analysis fingerprint is computed. The factory and target details are in
[docs/src/content/docs/processing/f0.md](docs/src/content/docs/processing/f0.md)
and [docs/src/content/docs/architecture/index.md](docs/src/content/docs/architecture/index.md).

## Expression and voice color

`VoiceStyle` is a synthesis-only value on `NoteParams`. The UTAU host parses
uppercase `C`/`Y`/`G` tokens from `Flags`; the engine fills a voicebank
default when the note has no style flag. WORLD folds clear/cry into `P_s` and
`A` per output frame, LLSM scales `VTMAGN` and the noise model, and
`GrowlShaper` runs after every backend. Because style is not in the config
fingerprint, an analysis cache is shared across colors.

The Python host owns the context-dependent features that a one-note resampler
cannot see: automatic vibrato, portamento, and breath insertion. They read the
song-level timeline but only fill gaps left by explicit UST `VBR`,
`PBS`/`PBW`/`PBY`, and breath markers. The details are in
[docs/src/content/docs/guides/expression.md](docs/src/content/docs/guides/expression.md).

## Assembly and neural paths

`test/utau-cli/render_ust.py` computes the UTAU placement, invokes the resampler per
note, and either hands the buffers back to `lessampler` in wavtool mode or to
feature-level neural assembly. The same binary selects wavtool mode from the
classic 15-argument UTAU form or from `--plan`. The wavtool applies UST
envelopes and overlap placement. With `join = "smooth"` in the plan,
`JoinPlanner` crossfades each pair of touching notes, aligns their phase and
matches their level; the classic form never does. The neural
path can resynthesize the finished mix (`--polish`) or assemble per-note
mel/F0 features and run the vocoder once (`--feature-plan`). See
[docs/src/content/docs/guides/rendering.md](docs/src/content/docs/guides/rendering.md) and [docs/src/content/docs/guides/neural.md](docs/src/content/docs/guides/neural.md).
Backend, assembly, F0 and voice-color choices are narrowed to recommended
combinations in
[docs/src/content/docs/processing/paths.md](docs/src/content/docs/processing/paths.md);
model deployment is in
[docs/src/content/docs/guides/neural-deployment.md](docs/src/content/docs/guides/neural-deployment.md).

## Details

Cache formats, threading rules, the backend extension checklist, and the GPU
note live in [docs/src/content/docs/architecture/index.md](docs/src/content/docs/architecture/index.md).
