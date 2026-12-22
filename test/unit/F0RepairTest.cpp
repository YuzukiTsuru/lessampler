#include "TestSupport.h"

#include <cmath>
#include <numbers>
#include <random>
#include <vector>

#include "Pitch/F0Repair.h"

using namespace lessampler;

namespace {

    F0Track steady() {
        F0Track track;
        track.frame_period = 5.0;
        track.f0.assign(200, 220.0);
        return track;
    }

}// namespace

int main() {
    auto clean = steady();
    for (std::size_t i = 0; i < clean.f0.size(); ++i) {
        clean.f0[i] *= 1.0 + 0.02 * std::sin(0.2 * static_cast<double>(i));
    }
    for (std::size_t i = 80; i < 100; ++i) {
        clean.f0[i] = 0.0;// A 100 ms consonant.
    }
    const auto untouched = clean.f0;
    RepairF0Track(clean);
    CHECK(clean.f0 == untouched);

    // Octave errors of any length, a short jump, a short gap, a lone frame.
    auto broken = steady();
    for (std::size_t i = 20; i < 60; ++i) {
        broken.f0[i] = 110.0;
    }
    broken.f0[70] = 440.0;
    broken.f0[90] = broken.f0[91] = 320.0;
    broken.f0[110] = broken.f0[111] = 0.0;
    for (std::size_t i = 150; i < 200; ++i) {
        broken.f0[i] = i == 175 ? 220.0 : 0.0;
    }
    RepairF0Track(broken);
    for (std::size_t i = 0; i < 150; ++i) {
        CHECK_NEAR(broken.f0[i], 220.0, 1e-6);
    }
    for (std::size_t i = 150; i < 200; ++i) {
        CHECK_NEAR(broken.f0[i], 0.0, 1e-12);
    }

    // Mains hum before the voice is not voice.
    auto hum = steady();
    for (std::size_t i = 0; i < 60; ++i) {
        hum.f0[i] = 50.0;
    }
    RepairF0Track(hum);
    CHECK_NEAR(hum.f0[30], 0.0, 1e-12);
    CHECK_NEAR(hum.f0[60], 220.0, 1e-9);

    // A breath after a vowel is not voice, a quiet vowel is.
    std::vector<double> samples(44100);
    std::mt19937 random(1);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double phase = 2.0 * std::numbers::pi * 220.0 * static_cast<double>(i) / 44100.0;
        const double noise = static_cast<double>(random()) / 2147483648.0 - 1.0;
        samples[i] = i < 26460 ? 0.3 * std::sin(phase) : i < 35280 ? 0.02 * noise
                                                                   : 0.02 * std::sin(phase);
    }
    auto breathing = steady();
    UnvoiceBreaths(breathing, samples, 44100);
    CHECK_NEAR(breathing.f0[60], 220.0, 1e-9);
    CHECK_NEAR(breathing.f0[140], 0.0, 1e-12);
    CHECK_NEAR(breathing.f0[180], 220.0, 1e-9);

    // The same breath in a recording that is mostly silence tracked as voice.
    std::vector<double> sparse(4 * 44100);
    for (std::size_t i = 0; i < sparse.size(); ++i) {
        sparse[i] = i < samples.size() ? samples[i] : 0.0005 * (static_cast<double>(random()) / 2147483648.0 - 1.0);
    }
    auto mostly_silent = steady();
    mostly_silent.f0.assign(800, 220.0);
    UnvoiceBreaths(mostly_silent, sparse, 44100);
    CHECK_NEAR(mostly_silent.f0[60], 220.0, 1e-9);
    CHECK_NEAR(mostly_silent.f0[140], 0.0, 1e-12);
    CHECK_NEAR(mostly_silent.f0[180], 220.0, 1e-9);
    CHECK_NEAR(mostly_silent.f0[600], 0.0, 1e-12);

    // A voiced consonant hisses, but its voice bar still repeats.
    auto buzzing = samples;
    double last = 0.0;
    for (std::size_t i = 26460; i < 35280; ++i) {
        const double white = static_cast<double>(random()) / 2147483648.0 - 1.0;
        buzzing[i] = 0.03 * std::sin(2.0 * std::numbers::pi * 220.0 * static_cast<double>(i) / 44100.0) +
                     0.04 * (white - last);
        last = white;
    }
    auto consonant = steady();
    UnvoiceBreaths(consonant, buzzing, 44100);
    CHECK_NEAR(consonant.f0[140], 220.0, 1e-9);

    // A melody has no single pitch to repair toward.
    F0Track melody;
    melody.frame_period = 5.0;
    for (int i = 0; i < 200; ++i) {
        melody.f0.push_back(220.0 * std::pow(2.0, i / 100.0));
    }
    const auto sung = melody.f0;
    RepairF0Track(melody);
    CHECK(melody.f0 == sung);

    return test::finish();
}
