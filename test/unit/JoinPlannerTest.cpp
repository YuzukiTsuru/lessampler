#include "TestSupport.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <random>
#include <span>
#include <vector>

#include "Assembly/JoinPlanner.h"
#include "Assembly/Mixer.h"
#include "Audio/WavFile.h"
#include "Host/Wavtool/WavtoolPlan.h"

using namespace lessampler;

namespace {

    constexpr int kRate = 44100;
    constexpr std::int64_t kLength = kRate / 2;
    constexpr std::int64_t kOverlap = kRate * 60 / 1000;

    std::vector<double> tone(double frequency, double phase, double amplitude, std::size_t count = kLength + 4410) {
        std::vector<double> samples(count);
        for (std::size_t i = 0; i < count; ++i) {
            const double angle = 2.0 * std::numbers::pi * frequency * static_cast<double>(i) / kRate + phase;
            samples[i] = amplitude * (std::sin(angle) + 0.5 * std::sin(2.0 * angle));
        }
        return samples;
    }

    std::vector<double> noise(unsigned seed) {
        std::mt19937 generator(seed);
        std::uniform_real_distribution<double> value(-0.3, 0.3);
        std::vector<double> samples(kLength + 4410);
        std::ranges::generate(samples, [&] { return value(generator); });
        return samples;
    }

    JoinNote note_of(const std::vector<double> &samples, std::int64_t position) {
        return JoinNote{samples, position, 0, kLength, Envelope::Default()};
    }

    // Two notes mixed with the planned join.
    std::vector<double> mix(JoinNote first, JoinNote second, const Join &join) {
        std::vector<double> output(static_cast<std::size_t>(second.position + second.length), 0.0);
        const auto add = [&](const JoinNote &note, const std::vector<double> &gains) {
            for (std::size_t i = 0; i < gains.size(); ++i) {
                const auto source = note.offset + static_cast<std::int64_t>(i);
                if (source >= 0 && static_cast<std::size_t>(source) < note.samples.size()) {
                    output[static_cast<std::size_t>(note.position) + i] += note.samples[static_cast<std::size_t>(source)] * gains[i];
                }
            }
        };
        add(first, JoinedGains(first, nullptr, &join, kRate));
        second.offset -= join.shift;
        add(second, JoinedGains(second, &join, nullptr, kRate));
        return output;
    }

    double rms_db(std::span<const double> samples) {
        double sum = 0.0;
        for (double value: samples) {
            sum += value * value;
        }
        return 10.0 * std::log10(sum / static_cast<double>(samples.size()));
    }

    // Highest and lowest level around the join, in windows of window samples.
    std::pair<double, double> level_range(const std::vector<double> &samples, std::size_t window) {
        const auto begin = static_cast<std::size_t>(kLength - 2 * kOverlap);
        const auto end = static_cast<std::size_t>(kLength + kOverlap);
        double low = 1e9;
        double high = -1e9;
        for (std::size_t start = begin; start + window <= end; start += window / 4) {
            const double level = rms_db(std::span(samples).subspan(start, window));
            low = std::min(low, level);
            high = std::max(high, level);
        }
        return {low, high};
    }

    int test_tones() {
        constexpr double frequency = 220.5;// 200 samples per period
        const auto first = tone(frequency, 0.0, 0.3);
        for (const double phase: {0.0, 0.5, 1.0, 1.5}) {
            const auto second = tone(frequency, phase * std::numbers::pi, 0.3);
            const auto join = PlanJoin(note_of(first, 0), note_of(second, kLength - kOverlap), kRate);
            REQUIRE(join.has_value());
            CHECK(std::abs(join->shift) <= 100);
            CHECK(join->similarity > 0.95);
            const auto [low, high] = level_range(mix(note_of(first, 0), note_of(second, kLength - kOverlap), *join), 400);
            CHECK(high - low < 1.0);
        }
        return 0;
    }

    int test_noise() {
        const auto first = noise(1);
        const auto second = noise(2);
        const auto join = PlanJoin(note_of(first, 0), note_of(second, kLength - kOverlap), kRate);
        REQUIRE(join.has_value());
        CHECK_EQ(join->shift, 0);
        CHECK(join->similarity < 0.2);
        CHECK_EQ(join->level_db, 0.0);
        const auto [low, high] = level_range(mix(note_of(first, 0), note_of(second, kLength - kOverlap), *join), 1000);
        CHECK(high - low < 1.5);
        return 0;
    }

    int test_level_glide() {
        const auto first = tone(220.5, 0.0, 0.2);
        const auto second = tone(220.5, 0.0, 0.4);
        const auto join = PlanJoin(note_of(first, 0), note_of(second, kLength - kOverlap), kRate);
        REQUIRE(join.has_value());
        CHECK_NEAR(join->level_db, 6.0, 0.1);
        const auto output = mix(note_of(first, 0), note_of(second, kLength - kOverlap), *join);

        // Each note keeps its own level away from the join, and no two
        // neighbouring periods differ by an audible step.
        const auto span = std::span(output);
        CHECK_NEAR(rms_db(span.subspan(8000, 400)), rms_db(std::span(first).first(400)), 0.1);
        CHECK_NEAR(rms_db(span.subspan(static_cast<std::size_t>(kLength) + 9000, 400)),
                   rms_db(std::span(second).first(400)), 0.1);
        double step = 0.0;
        for (std::size_t start = 8000; start + 600 < static_cast<std::size_t>(kLength) + 9000; start += 200) {
            step = std::max(step, std::abs(rms_db(span.subspan(start, 200)) - rms_db(span.subspan(start + 200, 200))));
        }
        CHECK(step < 0.5);

        const auto loud = tone(220.5, 0.0, 1.0);
        const auto limited = PlanJoin(note_of(first, 0), note_of(loud, kLength - kOverlap), kRate);
        REQUIRE(limited.has_value());
        CHECK_EQ(limited->level_db, 6.0);
        return 0;
    }

    int test_not_joined() {
        const auto samples = tone(220.5, 0.0, 0.3);
        CHECK(!PlanJoin(note_of(samples, 0), note_of(samples, kLength), kRate).has_value());
        CHECK(!PlanJoin(note_of(samples, 0), note_of(samples, kLength + 100), kRate).has_value());
        CHECK(!PlanJoin(note_of(samples, 1000), note_of(samples, 0), kRate).has_value());
        return 0;
    }

    int test_plan() {
        const auto root = std::filesystem::temp_directory_path() / "lessampler-joinplanner-test";
        std::filesystem::create_directories(root);
        WavFile::WriteMono(root / "a.wav", tone(220.5, 0.0, 0.3), kRate);
        WavFile::WriteMono(root / "b.wav", tone(220.5, 2.0, 0.3), kRate);

        const auto render = [&](std::string_view join, bool connected) {
            const auto plan_path = root / "plan.toml";
            const auto output = root / "out.wav";
            {
                std::ofstream plan(plan_path);
                plan << "output = '" << output.generic_string() << "'\nsample_rate = 44100\nchannels = 1\n"
                     << join << '\n';
                double position = -20.0;
                for (const char *name: {"a.wav", "b.wav"}) {
                    plan << "[[notes]]\ninput = '" << (root / name).generic_string() << "'\nposition_ms = " << position
                         << "\nlength_ms = 500.0\n";
                    if (connected) {
                        plan << "connected = true\n";
                    }
                    position += 440.0;
                }
            }
            WavtoolPlan::Run(WavtoolPlan::Parse(plan_path));
            return WavFile::ReadMono(output).samples;
        };

        const auto classic = render("", false);
        CHECK(classic == render("join = 'classic'", true));
        // Notes that do not touch render exactly as before.
        CHECK(classic == render("join = 'smooth'", false));
        CHECK(classic != render("join = 'smooth'", true));

        bool rejected = false;
        try {
            (void) render("join = 'other'", false);
        } catch (const std::exception &) {
            rejected = true;
        }
        CHECK(rejected);
        std::filesystem::remove_all(root);
        return 0;
    }

}// namespace

int main() {
    int failed = 0;
    failed += test_tones();
    failed += test_noise();
    failed += test_level_glide();
    failed += test_not_joined();
    failed += test_plan();
    return failed != 0 ? failed : test::finish();
}
