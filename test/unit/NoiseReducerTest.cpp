#include "TestSupport.h"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <random>
#include <span>
#include <vector>

#include "Audio/Dsp/NoiseReducer.h"
#include "Audio/Level.h"

using namespace lessampler;

namespace {

    constexpr int kRate = 44100;

    // Half a second of silence, a second of tone, half a second of silence.
    std::vector<double> sample(double noise_level) {
        std::vector<double> samples(2 * kRate);
        std::mt19937 random(3);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const double time = static_cast<double>(i) / kRate;
            if (time > 0.5 && time < 1.5) {
                for (int harmonic = 1; harmonic <= 10; ++harmonic) {
                    samples[i] += 0.2 / harmonic * std::sin(2.0 * std::numbers::pi * 220.0 * harmonic * time);
                }
            }
            samples[i] += noise_level * (static_cast<double>(random()) / 2147483648.0 - 1.0);
        }
        return samples;
    }

    double error_rms(const std::vector<double> &a, const std::vector<double> &b, std::size_t start, std::size_t count) {
        std::vector<double> difference(count);
        for (std::size_t i = 0; i < count; ++i) {
            difference[i] = a[start + i] - b[start + i];
        }
        return RootMeanSquare(difference);
    }

}// namespace

int main() {
    const auto clean = sample(0.0);

    // Clean recordings are returned bit for bit.
    CHECK(ReduceNoise(clean, kRate) == clean);
    const auto studio = sample(0.0003);
    CHECK(ReduceNoise(studio, kRate) == studio);

    const auto noisy = sample(0.02);
    const auto reduced = ReduceNoise(noisy, kRate);
    REQUIRE(reduced.size() == noisy.size());
    // The pause gets much quieter and the voice closer to the clean one.
    const std::span<const double> before(noisy);
    const std::span<const double> after(reduced);
    CHECK(RootMeanSquare(after.subspan(5000, 10000)) < 0.2 * RootMeanSquare(before.subspan(5000, 10000)));
    CHECK(error_rms(reduced, clean, 30000, 25000) < 0.6 * error_rms(noisy, clean, 30000, 25000));

    // Without a pause there is nothing to measure the noise from.
    const std::vector<double> sustained(noisy.begin() + 26000, noisy.begin() + 62000);
    CHECK(ReduceNoise(sustained, kRate) == sustained);

    // A sample cut tight starts with its consonant, which is not noise.
    const std::vector<double> tight(noisy.begin() + 22050 - 5292, noisy.begin() + 50000);
    CHECK(ReduceNoise(tight, kRate) == tight);

    // Neither is a vowel that fades out.
    auto fading = std::vector<double>(clean.begin() + 26000, clean.begin() + 66000);
    for (std::size_t i = 0; i < fading.size(); ++i) {
        fading[i] *= std::pow(10.0, -1.5 * static_cast<double>(i) / static_cast<double>(fading.size()));
    }
    CHECK(ReduceNoise(fading, kRate) == fading);

    CHECK(ReduceNoise(std::vector<double>(100, 0.1), kRate).size() == 100);
    return test::finish();
}
