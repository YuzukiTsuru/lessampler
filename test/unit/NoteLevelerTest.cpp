#include "TestSupport.h"

#include <algorithm>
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

    // The own vowel is at its level from its start, not only when the fixed
    // part ends: loud vowel, short gap, quiet vowel.
    auto syllable = tone(0.6, 0.12);
    syllable.resize(syllable.size() + static_cast<std::size_t>(0.06 * kRate), 0.0);
    const auto onset = syllable.size();
    const auto own = tone(0.25, 0.4);
    syllable.insert(syllable.end(), own.begin(), own.end());
    LevelNote(syllable, kRate, 300.0, 1.0);
    const auto after = static_cast<std::size_t>(0.03 * kRate);
    CHECK_NEAR(decibels(SustainedLevel(std::span(syllable).subspan(onset + after, 2 * after), kRate) / level), 0.0, 1.5);

    // A quiet nasal before the vowel is raised, a lead-in from silence is not.
    for (const bool lead_in: {false, true}) {
        auto entry = tone(0.02, 0.3);
        if (lead_in) {
            std::fill_n(entry.begin(), entry.size() / 10, 0.0);
        }
        const auto quiet = entry.size() / 3;
        const auto vowel = tone(0.25, 0.4);
        entry.insert(entry.end(), vowel.begin(), vowel.end());
        const auto before = std::vector<double>(entry);
        LevelNote(entry, kRate, 300.0, 1.0);
        const auto change = [&](std::size_t begin, std::size_t length) {
            return decibels(SustainedLevel(std::span(entry).subspan(begin, length), kRate) /
                            SustainedLevel(std::span(before).subspan(begin, length), kRate));
        };
        const double raised = change(quiet / 2, quiet / 2) - change(before.size() - quiet, quiet);
        CHECK(lead_in ? std::abs(raised) < 1.0 : raised > 6.0);
    }

    // A CV sample swells into its vowel; its start is not a previous vowel.
    auto swelling = tone(0.25, 0.7);
    const auto ramp = static_cast<std::size_t>(0.16 * kRate);
    for (std::size_t i = 0; i < ramp; ++i) {
        swelling[i] *= std::pow(10.0, -1.5 * (1.0 - static_cast<double>(i) / static_cast<double>(ramp)));
    }
    const auto start_distance = [&] {
        return decibels(SustainedLevel(std::span(swelling).first(ramp / 4), kRate) /
                        SustainedLevel(std::span(swelling).subspan(ramp), kRate));
    };
    const double swell = start_distance();
    LevelNote(swelling, kRate, 200.0, 1.0);
    CHECK_NEAR(start_distance(), swell, 1.5);

    // A breathy vowel is still a vowel: more hiss than voice, and quiet.
    auto breathy = tone(0.5, 0.3);
    const auto whisper = breathy.size();
    const auto voice = tone(0.15, 0.3);
    std::mt19937 rasp(6);
    double previous = 0.0;
    for (const double value: voice) {
        const double white = static_cast<double>(rasp()) / 2147483648.0 - 1.0;
        breathy.push_back(value + 0.035 * (white - previous));
        previous = white;
    }
    const double difference = decibels(SustainedLevel(std::span(breathy).subspan(whisper), kRate) /
                                       SustainedLevel(std::span(breathy).first(whisper / 3), kRate));
    LevelNote(breathy, kRate, 300.0, 1.0);
    CHECK(decibels(SustainedLevel(std::span(breathy).subspan(whisper), kRate) /
                   SustainedLevel(std::span(breathy).first(whisper / 3), kRate)) > difference + 3.0);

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
