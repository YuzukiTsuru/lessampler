#include "TestSupport.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <random>
#include <span>
#include <vector>

#include "Audio/Level.h"
#include "Audio/NoteLeveler.h"

using namespace lessampler;

namespace {

    constexpr int kRate = 44100;

    // A pulse-like periodic tone with about the crest factor of a vowel.
    std::vector<double> tone(double amplitude, double seconds) {
        std::vector<double> samples(static_cast<std::size_t>(seconds * kRate));
        for (std::size_t i = 0; i < samples.size(); ++i) {
            for (int harmonic = 1; harmonic <= 6; ++harmonic) {
                samples[i] += amplitude / 6.0 *
                              std::cos(2.0 * std::numbers::pi * 220.0 * harmonic * static_cast<double>(i) / kRate);
            }
        }
        return samples;
    }

    double decibels(double ratio) { return 20.0 * std::log10(ratio); }

}// namespace

int main() {
    // The input level does not matter.
    auto quiet = tone(0.01, 0.5);
    auto loud = tone(0.9, 0.5);
    LevelNote(quiet, kRate, 0.0, 1.0);
    LevelNote(loud, kRate, 0.0, 1.0);
    const double level = SustainedLevel(loud, kRate);
    CHECK_NEAR(SustainedLevel(quiet, kRate), level, 1e-9);

    // A click takes the peak but not the level.
    auto clicked = tone(0.5, 0.5);
    clicked[5000] = 0.68;
    LevelNote(clicked, kRate, 0.0, 1.0);
    CHECK_NEAR(decibels(SustainedLevel(clicked, kRate) / level), 0.0, 0.2);

    // Neither does a louder previous vowel ahead of the sustained part, which
    // ends up at the same level itself.
    auto joined = tone(0.6, 0.2);
    const auto head = joined.size();
    const auto vowel = tone(0.25, 0.3);
    joined.insert(joined.end(), vowel.begin(), vowel.end());
    LevelNote(joined, kRate, 200.0, 1.0);
    CHECK_NEAR(decibels(SustainedLevel(std::span(joined).subspan(head), kRate) / level), 0.0, 0.5);
    CHECK_NEAR(decibels(SustainedLevel(std::span(joined).first(head / 3), kRate) / level), 0.0, 1.0);

    // A loud hissing consonant stays below a quiet vowel instead of being
    // lifted along with it.
    std::mt19937 hiss(2);
    std::vector<double> sibilant(static_cast<std::size_t>(0.15 * kRate));
    double before = 0.0;
    for (double &value: sibilant) {
        const double white = static_cast<double>(hiss()) / 4294967295.0 - 0.5;
        value = white - before;
        before = white;
    }
    const auto consonant = sibilant.size();
    const auto quiet_vowel = tone(0.1, 0.3);
    sibilant.insert(sibilant.end(), quiet_vowel.begin(), quiet_vowel.end());
    LevelNote(sibilant, kRate, 150.0, 1.0);
    CHECK(decibels(SustainedLevel(std::span(sibilant).first(consonant), kRate) / level) < -4.0);

    // A breath after a vowel keeps its recorded distance to the vowel.
    auto sigh = tone(0.3, 0.3);
    const auto sung = sigh.size();
    std::mt19937 air(4);
    for (std::size_t i = 0; i < sung; ++i) {
        sigh.push_back(0.02 * (static_cast<double>(air()) / 2147483648.0 - 1.0));
    }
    const auto distance = [&] {
        return decibels(SustainedLevel(std::span(sigh).subspan(sung), kRate) /
                        SustainedLevel(std::span(sigh).first(sung / 3), kRate));
    };
    const double recorded = distance();
    LevelNote(sigh, kRate, 300.0, 1.0);
    CHECK_NEAR(distance(), recorded, 0.5);

    // A slow fade inside the vowel is evened out.
    auto fading = tone(0.5, 1.0);
    for (std::size_t i = 0; i < fading.size(); ++i) {
        fading[i] *= std::pow(10.0, -6.0 / 20.0 * static_cast<double>(i) / static_cast<double>(fading.size()));
    }
    LevelNote(fading, kRate, 0.0, 1.0);
    const auto quarter = fading.size() / 4;
    CHECK(decibels(SustainedLevel(std::span(fading).first(quarter), kRate) /
                   SustainedLevel(std::span(fading).last(quarter), kRate)) < 2.5);

    // Volume scales linearly.
    auto half = tone(0.5, 0.5);
    LevelNote(half, kRate, 0.0, 0.5);
    CHECK_NEAR(SustainedLevel(half, kRate), 0.5 * level, 1e-9);

    // Breath noise keeps the classic peak of 0.5.
    std::vector<double> noise(22050);
    std::mt19937 random(1);
    for (double &value: noise) {
        value = static_cast<double>(random()) / 4294967295.0 - 0.5;
    }
    noise[3000] = std::numeric_limits<double>::quiet_NaN();
    LevelNote(noise, kRate, 0.0, 1.0);
    CHECK_NEAR(Peak(noise), 0.5, 1e-9);
    CHECK_NEAR(noise[3000], 0.0, 1e-12);

    std::vector<double> zeros(100, 0.0);
    LevelNote(zeros, kRate, 0.0, 1.0);
    CHECK_NEAR(Peak(zeros), 0.0, 1e-12);

    return test::finish();
}
