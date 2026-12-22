#include "TestSupport.h"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <random>
#include <vector>

#include "Synthesis/World/BreathyVoice.h"

using namespace lessampler;

int main() {
    constexpr int kRate = 44100;
    constexpr double kPitch = 220.0;

    // Half a second of clear voice, then the same pitch below 600 Hz with
    // nothing but noise above it: a voice fading into breath.
    std::vector<double> samples(kRate);
    std::mt19937 random(4);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double phase = 2.0 * std::numbers::pi * kPitch * static_cast<double>(i) / kRate;
        const bool breathy = i >= samples.size() / 2;
        for (int harmonic = 1; harmonic <= (breathy ? 2 : 14); ++harmonic) {
            samples[i] += 0.1 / harmonic * std::sin(harmonic * phase);
        }
        if (breathy) {
            samples[i] += 0.05 * (static_cast<double>(random()) / 2147483648.0 - 1.0);
        }
    }

    WorldModel model;
    model.fs = kRate;
    model.frame_period = 5.0;
    model.fft_size = 2048;
    model.w_length = model.fft_size / 2 + 1;
    model.x_length = samples.size();
    model.f0.assign(200, kPitch);
    model.f0[160] = 0.0;
    model.aperiodicity.assign(200, static_cast<std::size_t>(model.w_length), 0.001);
    RestoreBreathyVoice(samples, model);

    const auto bin = [&](double hertz) { return static_cast<std::size_t>(hertz / kRate * model.fft_size); };
    // Clear voice is not touched at all.
    for (std::size_t frame = 5; frame < 90; ++frame) {
        for (const double value: model.aperiodicity[frame]) {
            CHECK(value == 0.001);
        }
    }
    // Breath gets its air back above the voice bar, and only up to 3 kHz.
    CHECK(model.aperiodicity[140][bin(2000.0)] > 0.5);
    CHECK(model.aperiodicity[140][bin(2000.0)] <= 1.0);
    CHECK(model.aperiodicity[140][bin(300.0)] == 0.001);
    CHECK(model.aperiodicity[140][bin(5000.0)] == 0.001);
    // Unvoiced frames are noise already.
    CHECK(model.aperiodicity[160][bin(2000.0)] == 0.001);

    // Samples too short for the pitch leave the model alone.
    model.aperiodicity.assign(200, static_cast<std::size_t>(model.w_length), 0.001);
    RestoreBreathyVoice(std::vector<double>(100, 0.1), model);
    CHECK(model.aperiodicity[0][bin(2000.0)] == 0.001);

    return test::finish();
}
