#include "TestSupport.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <stdexcept>
#include <vector>

#include "Audio/Resample.h"
#include "Synthesis/Neural/MelSpectrogram.h"
#include "Synthesis/Neural/NeuralFeatures.h"

using namespace lessampler;

namespace {

    constexpr double pi = std::numbers::pi;

    std::vector<double> sine(int sample_rate, double frequency, double seconds) {
        const auto count = static_cast<std::size_t>(sample_rate * seconds);
        std::vector<double> samples(count);
        for (std::size_t i = 0; i < count; ++i) {
            samples[i] = 0.5 * std::sin(2.0 * pi * frequency * static_cast<double>(i) / sample_rate);
        }
        return samples;
    }

    double pitch_of(const std::vector<double> &samples, int sample_rate) {
        const std::size_t start = samples.size() / 4;
        const std::size_t length = samples.size() / 2;
        const int min_lag = std::max(2, sample_rate / 1000);
        const int max_lag = std::min(sample_rate / 80, static_cast<int>(length) - 1);
        double best_score = 0.0;
        int best_lag = 0;
        for (int lag = min_lag; lag <= max_lag; ++lag) {
            double score = 0.0;
            for (std::size_t i = 0; i + static_cast<std::size_t>(lag) < length; ++i) {
                score += samples[start + i] * samples[start + i + static_cast<std::size_t>(lag)];
            }
            if (score > best_score) {
                best_score = score;
                best_lag = lag;
            }
        }
        return best_lag > 0 ? static_cast<double>(sample_rate) / best_lag : 0.0;
    }

}// namespace

int main() {
    const auto source = sine(44100, 440.0, 1.0);
    const auto same = Resample(source, 44100, 44100);
    CHECK_EQ(same.size(), source.size());
    CHECK(same == source);

    const auto half = sine(22050, 440.0, 1.0);
    const auto upsampled = Resample(half, 22050, 44100);
    CHECK_EQ(upsampled.size(), half.size() * 2);
    CHECK_NEAR(pitch_of(upsampled, 44100), 440.0, 2.0);
    const auto downsampled = Resample(upsampled, 44100, 22050);
    CHECK_EQ(downsampled.size(), half.size());
    CHECK_NEAR(pitch_of(downsampled, 22050), 440.0, 2.0);

    MelSpectrogram extractor;
    const auto features = extractor.Extract(source, 44100, 0.111);
    CHECK_EQ(features.size(), static_cast<std::size_t>(172) * extractor.spec().mel_bins);
    double maximum = -1e30;
    for (float value: features) {
        CHECK(std::isfinite(value));
        maximum = std::max(maximum, static_cast<double>(value));
    }
    CHECK(maximum > std::log(1e-5));

    const std::vector<double> silence(44100, 0.0);
    const auto silent_features = extractor.Extract(silence, 44100, 0.111);
    CHECK_EQ(silent_features.size(), static_cast<std::size_t>(172) * extractor.spec().mel_bins);
    for (float value: silent_features) {
        CHECK_NEAR(value, std::log(1e-5), 1e-5);
    }

    const auto pc_spec = NeuralVocoderSpec::Preset("pc-nsf-hifigan");
    CHECK_EQ(pc_spec.hop_size, 512);
    CHECK_EQ(pc_spec.fft_size, 2048);
    CHECK_EQ(pc_spec.mel_bins, 128);
    CHECK(pc_spec.has_uv == false);
    CHECK(pc_spec.pitch_controllable);
    CHECK(pc_spec.normalize_mel == false);
    CHECK(pc_spec.Validate().empty());

    MelSpectrogram pc_extractor(pc_spec);
    const auto pc_features = pc_extractor.Extract(source, 44100, 0.111);
    // 1 s + 2 * (2048 - 512) / 2 padding, hop 512 -> 86 frames.
    CHECK_EQ(pc_features.size(), static_cast<std::size_t>(86) * pc_spec.mel_bins);

    auto log_spec = pc_spec;
    log_spec.hop_size = 256;
    log_spec.mel_base = MelBase::Log10;
    MelSpectrogram log_extractor(log_spec);
    const auto log_silence = log_extractor.Extract(silence, 44100, 0.111);
    for (float value: log_silence) {
        CHECK_NEAR(value, std::log10(1e-5), 1e-5);
    }

    auto invalid = pc_spec;
    invalid.mel_fmax = 30000.0;
    CHECK(!invalid.Validate().empty());
    CHECK(pc_spec.fingerprint() != invalid.fingerprint());

    bool rejected = false;
    try {
        (void) NeuralVocoderSpec::Preset("not-a-vocoder");
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    CHECK(rejected);

    // A partial trailing hop keeps its own frame.
    CHECK_EQ(PadToHop(source, 512).size(), static_cast<std::size_t>(87) * 512);
    CHECK_EQ(PadToHop(std::vector<double>(1024, 0.0), 512).size(), static_cast<std::size_t>(1024));
    CHECK(PadToHop(std::vector<double>{}, 512).empty());

    // F0 never blends with the unvoiced zero at a voicing boundary.
    F0Track track;
    track.frame_period = 5.0;
    track.f0.assign(200, 0.0);
    std::fill(track.f0.begin() + 41, track.f0.begin() + 120, 440.0);
    std::vector<float> f0;
    std::vector<float> uv;
    BuildMelF0Track(track, 80, f0, uv, pc_spec);
    CHECK(std::ranges::count(uv, 0.0f) > 0);
    CHECK(std::ranges::count(uv, 1.0f) > 0);
    for (float value: f0) {
        CHECK_NEAR(value, 440.0, 1e-3);
    }

    // A glide is interpolated between analysis frames, not stepped.
    for (std::size_t i = 0; i < track.f0.size(); ++i) {
        track.f0[i] = 200.0 + static_cast<double>(i);
    }
    BuildMelF0Track(track, 80, f0, uv, pc_spec);
    for (std::size_t i = 0; i < f0.size(); ++i) {
        CHECK_NEAR(f0[i], 200.0 + static_cast<double>(i) * 512.0 * 1000.0 / 44100.0 / 5.0, 1e-3);
    }

    // Songs are cut in their pauses, not in a one-frame dip.
    std::vector<float> loud(100 * 2, 0.0f);
    loud[2 * 35] = loud[2 * 35 + 1] = -9.0f;
    std::fill(loud.begin() + 2 * 40, loud.begin() + 2 * 50, -5.0f);
    const auto cuts = QuietCuts(loud, 2, 20, 60);
    CHECK(cuts.size() == 3);
    CHECK(cuts.front() == 0 && cuts.back() == 100);
    CHECK(cuts[1] >= 43 && cuts[1] <= 47);
    CHECK(QuietCuts(loud, 2, 20, 100).size() == 2);

    CHECK_NEAR(MelSilenceThreshold(pc_spec), -9.2, 1e-5);
    CHECK_NEAR(MelSilenceThreshold(log_spec), -9.2 / std::numbers::ln10, 1e-5);

    return test::finish();
}
