#include "TestSupport.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <string_view>
#include <vector>

#include "Audio/AudioInfo.h"
#include "Audio/PeakNormalizer.h"
#include "Audio/WavFile.h"
#include "Config/Config.h"
#include "Host/Resampler/NoteParamsBuilder.h"
#include "Host/Resampler/ResamplerProtocol.h"
#include "Synthesis/World/WorldAnalyzer.h"
#include "Synthesis/World/WorldSynthesizer.h"
#include "Synthesis/World/WorldTransform.h"

using namespace lessampler;

int main() {
    const auto data_path = std::filesystem::path(LESSAMPLER_TEST_DATA_DIR) / "vaiueo2d.wav";
    const auto wav = WavFile::ReadMono(data_path);

    Config configure;
    const auto model = AnalyzeWorld(wav.samples, wav.sample_rate, configure);

    const std::array<std::string_view, 14> args{
            "lessampler", "vaiueo2d.wav", "out.wav", "A4", "100", "", "0", "1000",
            "100", "0", "100", "0", "!120", ""};

    const AudioInfo info{model.fs, model.x_length, model.frame_period};
    const auto params = BuildNoteParams(ResamplerProtocol::Parse(args), info);
    const auto transformed = TransformWorld(model, params);
    CHECK_EQ(transformed.f0.size(), static_cast<std::size_t>(params.required_frame));
    CHECK_EQ(transformed.spectrogram.rows(), transformed.f0.size());
    CHECK_EQ(transformed.aperiodicity.rows(), transformed.f0.size());

    auto output = SynthesizeWorld(transformed, params.output_samples);
    CHECK_EQ(output.size(), static_cast<std::size_t>(params.output_samples));

    bool finite = true;
    double peak = 0.0;
    for (double value: output) {
        finite = finite && std::isfinite(value);
        peak = std::max(peak, std::abs(value));
    }
    CHECK(finite);
    CHECK(peak > 0.0);

    NormalizePeak(output, params.volume);

    bool amp_finite = true;
    bool amp_in_range = true;
    for (double value: output) {
        amp_finite = amp_finite && std::isfinite(value);
        amp_in_range = amp_in_range && std::abs(value) <= 1.0;
    }
    CHECK(amp_finite);
    CHECK(amp_in_range);

    return test::finish();
}
