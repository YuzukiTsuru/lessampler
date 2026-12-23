#include "TestSupport.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <optional>
#include <vector>

#include "Assembly/PhraseDynamics.h"

using namespace lessampler;

namespace {

    TimelineNote note(double position_ms, double length_ms, std::optional<double> pitch) {
        TimelineNote result;
        result.position_ms = position_ms;
        result.length_ms = length_ms;
        result.pitch = pitch;
        return result;
    }

    double at(const std::vector<double> &curve, double time_ms) {
        return curve[static_cast<std::size_t>(time_ms / PhraseDynamics::hop_ms)];
    }

}// namespace

int main() {
    {
        // The higher note is louder, by a bounded amount, and nothing steps.
        const std::vector notes{note(0, 300, 60.0), note(300, 300, 60.0), note(600, 300, 67.0), note(900, 300, 100.0)};
        const auto curve = PhraseDynamics::Curve(notes);
        CHECK(at(curve, 750) - at(curve, 450) > 2.0);
        CHECK(at(curve, 1050) - at(curve, 450) < 4.5);
        for (std::size_t i = 1; i < curve.size(); ++i) {
            CHECK(std::abs(curve[i] - curve[i - 1]) < 0.6);
        }
    }
    {
        // Low notes give way less than high notes stand out.
        const std::vector notes{note(0, 300, 45.0), note(300, 600, 60.0), note(900, 300, 67.0)};
        const auto curve = PhraseDynamics::Curve(notes);
        CHECK(at(curve, 600) - at(curve, 150) < 3.0);
        CHECK(at(curve, 1050) > at(curve, 600));
    }
    {
        // A phrase on one pitch rises and falls, and the song keeps its level.
        std::vector<TimelineNote> notes;
        for (int i = 0; i < 10; ++i) {
            notes.push_back(note(200.0 * i, 200.0, 60.0));
        }
        const auto curve = PhraseDynamics::Curve(notes);
        CHECK(at(curve, 1100) > at(curve, 50) + 0.8);
        CHECK(at(curve, 1100) > at(curve, 1950) + 1.5);
        const double mean = std::accumulate(curve.begin(), curve.end(), 0.0) / static_cast<double>(curve.size());
        CHECK(std::abs(mean) < 0.1);
    }
    {
        // A long note swells and then relaxes.
        const auto curve = PhraseDynamics::Curve(std::vector{note(0, 1000, 60.0)});
        CHECK(at(curve, 400) > at(curve, 0) + 0.5);
        CHECK(at(curve, 400) > at(curve, 990) + 1.5);
    }
    {
        // Without pitches or without an amount, the audio stays bit-exact.
        std::vector<double> samples(44100, 0.25);
        const auto original = samples;
        PhraseDynamics::Process(samples, 44100, 1, std::vector{note(0, 1000, std::nullopt)}, 1.0);
        CHECK(samples == original);
        PhraseDynamics::Process(samples, 44100, 1, std::vector{note(0, 1000, 60.0)}, 0.0);
        CHECK(samples == original);
        PhraseDynamics::Process(samples, 44100, 1, std::vector{note(0, 400, 55.0), note(400, 600, 67.0)}, 1.0);
        CHECK(samples != original);
        CHECK(std::ranges::all_of(samples, [](double value) { return std::isfinite(value); }));
    }
    return test::finish();
}
