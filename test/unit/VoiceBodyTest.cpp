#include "TestSupport.h"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "Audio/Dsp/VoiceBody.h"

using namespace lessampler;

namespace {

    constexpr int rate = 44100;

    // A 400 Hz and a 2 kHz partial, the second one level_db above the first.
    std::vector<double> voice(double level_db, int channels = 1) {
        const double high = 0.1 * std::pow(10.0, level_db / 20.0);
        std::vector<double> samples;
        for (int i = 0; i < rate; ++i) {
            const double time = 2.0 * std::numbers::pi * i / rate;
            for (int channel = 0; channel < channels; ++channel) {
                samples.push_back(0.1 * std::sin(400.0 * time) + high * std::sin(2000.0 * time));
            }
        }
        return samples;
    }

    double amplitude(const std::vector<double> &samples, double frequency) {
        double real = 0.0;
        double imaginary = 0.0;
        const std::size_t begin = samples.size() / 2;
        for (std::size_t i = begin; i < samples.size(); ++i) {
            const double phase = 2.0 * std::numbers::pi * frequency * static_cast<double>(i) / rate;
            real += samples[i] * std::cos(phase);
            imaginary += samples[i] * std::sin(phase);
        }
        return 2.0 * std::hypot(real, imaginary) / static_cast<double>(samples.size() - begin);
    }

}// namespace

int main() {
    {
        // A full voice stays bit-exact.
        const auto input = voice(-10.0);
        auto output = input;
        CHECK(VoiceBody::Process(output, rate, 1, -3.0, 6.0) == 0.0);
        CHECK(output == input);
    }
    {
        // A thin one ends at the target, and only its low partial is lifted.
        auto output = voice(0.0);
        const double gain = VoiceBody::Process(output, rate, 1, -3.0, 6.0);
        CHECK(gain > 2.0 && gain < 6.0);
        const double low = amplitude(output, 400.0);
        const double high = amplitude(output, 2000.0);
        CHECK(std::abs(20.0 * std::log10(high / low) + 3.0) < 0.2);
        CHECK(std::abs(20.0 * std::log10(high / 0.1)) < 0.3);
    }
    {
        // The lift has a limit, and level and channel count do not matter.
        CHECK(VoiceBody::Shortfall(voice(20.0), rate, 1, -3.0, 6.0) == 6.0);
        auto quiet = voice(0.0);
        for (double &value: quiet) {
            value *= 0.05;
        }
        const double gain = VoiceBody::Shortfall(voice(0.0), rate, 1, -3.0, 6.0);
        CHECK(std::abs(VoiceBody::Shortfall(quiet, rate, 1, -3.0, 6.0) - gain) < 0.01);
        CHECK(std::abs(VoiceBody::Shortfall(voice(0.0, 2), rate, 2, -3.0, 6.0) - gain) < 0.01);
    }
    {
        std::vector<double> silence(rate, 0.0);
        CHECK(VoiceBody::Process(silence, rate, 1, -3.0, 6.0) == 0.0);
        std::vector<double> brief(100, 0.5);
        CHECK(VoiceBody::Process(brief, rate, 1, -3.0, 6.0) == 0.0);
    }
    return test::finish();
}
