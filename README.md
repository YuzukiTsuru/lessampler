<div align="center"><img width="80" src="assets/icon_128.gif" alt="lessampler logo"></div>
<h1 align="center"><b>lessampler</b></h1>
<p align="center">
  lessampler is a Singing Voice Synthesizer
</p>

[![forthebadge](https://forthebadge.com/images/badges/contains-cat-gifs.svg)](https://forthebadge.com)

## Download

***Currently lessampler is still under development, there are many bugs that need to be fixed, but welcome to participate in the test.***

You can find the alpha version at [Release](https://github.com/YuzukiTsuru/lessampler/releases)

## Features

- Multiple models
  - [x] World
  - [x] llsm (optional build)
  - [x] NHVSing-compatible neural vocoder (optional build)
- Multiple F0 estimators
  - [x] Harvest and DIO + StoneMask
  - [x] LLSM refinement (`llsm_refine_f0`)
  - [x] RMVPE ONNX (optional model; weights not bundled)
- Global Transform Control
  - [x] Precise Pitch Shift and Time Stretch
  - [x] FFT Size, Samples Number, Estimation Floor and so on
  - [x] Automatic breath, vibrato, and portamento (sample or synthesized breath)
  - [x] Voice color presets (clear, cry, growl) with per-note start-to-end morph
  - [ ] Support timbre gender change
- Multiple Interactive Interfaces
  - [x] [UTAU](http://utau2008.xrea.jp/) Interface
  - [ ] [OpenUTAU](https://github.com/stakira/OpenUtau) Interface
  - [ ] Library Interface
- Neural Network Vocoder
  - [x] Optional singing-voice neural vocoder backend
  - [x] Whole-song neural resynthesis
  - [x] Feature-level neural assembly
  - [ ] Voice Conversion and Audio Style Transfer
  - [ ] Noise reduction enhanced MOS
- Quality Evaluation
  - [x] Standardized SingMOS-Pro MOS report
  - [x] F0, seam, silence and level metrics

## Build status

| Ubuntu | Windows | macOS |
| --- | --- | --- |
| [![CMake Ubuntu](https://github.com/YuzukiTsuru/lessampler/actions/workflows/cmake-ubuntu.yml/badge.svg)](https://github.com/YuzukiTsuru/lessampler/actions/workflows/cmake-ubuntu.yml) | [![CMake Windows](https://github.com/YuzukiTsuru/lessampler/actions/workflows/cmake-windows.yml/badge.svg)](https://github.com/YuzukiTsuru/lessampler/actions/workflows/cmake-windows.yml) | [![CMake macOS](https://github.com/YuzukiTsuru/lessampler/actions/workflows/cmake-macos.yml/badge.svg)](https://github.com/YuzukiTsuru/lessampler/actions/workflows/cmake-macos.yml) |

## Quick start

Requires CMake 3.30+, a C++26 compiler (GCC 15+, Clang 19+, or MSVC in latest mode), and initialized submodules. See [docs/src/content/docs/getting-started/build.md](docs/src/content/docs/getting-started/build.md) for every preset and optional dependency.

```bash
git clone --recursive https://github.com/YuzukiTsuru/lessampler
cd lessampler

cmake --preset max-gcc
cmake --build --preset max-gcc -j
ctest --preset max-gcc --output-on-failure
```

The executable lands in `build/max-gcc/bin/lessampler`; it is the resampler, the wavtool and the CLI. `lessampler.less` is created next to the binary on first run.

For a scenario preset, generate the config instead of editing every field:

```bash
python3 scripts/lessampler_config.py --list
python3 scripts/lessampler_config.py --scenario nhv-note \
  --models-dir ./models \
  --output build/max-gcc/bin/lessampler.less --force
```

## Backends

WORLD is always built. LLSM (`libllsm2`, GPLv3) and the neural backend are optional; the maximal preset enables both. The neural path supports NHVSing and OpenVPI PC-NSF-HiFiGAN contracts through `[neural] preset` and per-field overrides. It can render per note, resynthesize a whole assembled mix (`--polish`), or assemble per-note mel/F0 features and run the vocoder once (`--feature-plan`). F0 is a separate axis: `[f0] estimator` selects Harvest, DIO, LLSM refinement, or RMVPE; `auto` follows the backend. Model weights are not bundled. See [docs/src/content/docs/guides/neural.md](docs/src/content/docs/guides/neural.md) and [docs/src/content/docs/processing/f0.md](docs/src/content/docs/processing/f0.md).

## Configuration

`lessampler.less` is TOML. `[audio_model] backend` is `"world"`, `"llsm"`, or `"neural"`; the neural backend also needs `[neural] model_path`. `[f0] estimator` is `"auto"`, `"harvest"`, `"dio"`, `"llsm"`, or `"neural"`; RMVPE also needs `[f0] neural_model_path`. `[style] default` sets the voice color for a voicebank (`natural`, `clear`, `cry`, `growl`). The [configurator](docs/src/content/docs/getting-started/configurator.md) writes scenario presets; [DNN deployment](docs/src/content/docs/guides/neural-deployment.md) lists ONNX Runtime setup and model download URLs. Caches and performance notes are in [docs/src/content/docs/getting-started/configuration.md](docs/src/content/docs/getting-started/configuration.md).

## Rendering a UST

`test/utau-cli/render_ust.py` (implemented in `test/utau-cli/lessampler_host`) renders a `.ust` with `lessampler` and assembles the notes with the same binary in wavtool mode. The host applies preutterance/overlap placement, UST envelopes, velocity, `prefix.map` pitch folders, and the oto cutoff. Touching notes are crossfaded, phase-aligned and level-matched; `--join classic` turns that off:

```bash
./scripts/render_data.sh

python3 test/utau-cli/render_ust.py \
  --ust path/to/song.ust \
  --voicebank path/to/voicebank \
  --output build/song.wav \
  --lessampler build/max-gcc/bin/lessampler \
  --polish
```

`--feature` selects feature-level neural assembly instead; `--polish` runs whole-song resynthesis after the wavtool. `--master` selects the final tone/level preset (`none`, `natural`, `warm` (default), or `power`), applied after assembly and after any neural pass. Automatic breath, vibrato, and portamento are on by default and only fill gaps; `--expression`, `--auto-*`, and `--no-auto-*` control them. Voice color is read from UST `Flags` (`C`/`Y`/`G`, with `>` for a start-to-end morph) or from `[style]` in the voicebank config. The wavtool mode is selected by the classic 15-argument UTAU form or by `--plan`; the protocol, plan format, placement geometry, and remaining limitations are in [docs/src/content/docs/guides/rendering.md](docs/src/content/docs/guides/rendering.md).

## Documentation

The documentation is published at <https://yuzukitsuru.github.io/lessampler/>. The site and source pages are in [`docs/`](docs/):

- Getting started: [Build](docs/src/content/docs/getting-started/build.md), [Configuration](docs/src/content/docs/getting-started/configuration.md), [Configuration configurator](docs/src/content/docs/getting-started/configurator.md)
- Guides: [Rendering a UST](docs/src/content/docs/guides/rendering.md), [Expression and voice color](docs/src/content/docs/guides/expression.md), [Neural backends](docs/src/content/docs/guides/neural.md), [DNN deployment](docs/src/content/docs/guides/neural-deployment.md), [Quality evaluation](docs/src/content/docs/guides/quality.md)
- Internals: [Processing pipeline](docs/src/content/docs/processing/index.md), [Choosing a synthesis path](docs/src/content/docs/processing/paths.md), [F0 estimation](docs/src/content/docs/processing/f0.md), [Architecture details](docs/src/content/docs/architecture/index.md)

## Special Thanks

[@shine5402](https://github.com/shine5402)  
[@hyperzlib](https://github.com/hyperzlib)

## License

```
 Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.

  This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Lesser General Public License v3.0 as published by
 the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

  You should have received a copy of the GNU Lesser General Public License v3.0
along with this program. If not, see <http://www.gnu.org/licenses/>.
```

The default build is LGPL-3.0. Builds configured with `-DLESSAMPLER_ENABLE_LLSM=ON` link the GPLv3 libllsm2 library and are distributed under GPLv3. The optional neural backend links ONNX Runtime (MIT) and does not bundle model weights.
