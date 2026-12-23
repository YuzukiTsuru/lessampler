#include "TestSupport.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "Config/Config.h"
#include "Synthesis/NoteParams.h"
#include "Synthesis/World/WorldTransform.h"

using namespace lessampler;

namespace {

    WorldModel make_model() {
        WorldModel model;
        model.fs = 44100;
        model.frame_period = 5.0;
        model.fft_size = 1024;
        model.w_length = 513;
        model.x_length = 44100;
        model.f0.assign(200, 440.0);
        model.spectrogram.assign(200, 513, 0.1);
        model.aperiodicity.assign(200, 513, 0.5);
        return model;
    }

    NoteParams make_params() {
        NoteParams params;
        params.target_f0 = 440.0;
        params.offset = 0.0;
        params.velocity = 1.0;
        params.required_length = 500.0;
        params.fixed_length = 100.0;
        params.base_length = 100.0;
        params.stretch_ratio = 0.5;
        params.output_samples = 11026;
        params.required_frame = 100;
        params.pitch_step = 256;
        params.pitch_bend.assign(11, 0);
        params.modulation = 0;
        return params;
    }

}// namespace

int main() {
    const auto model = make_model();
    const auto params = make_params();

    const auto transformed = TransformWorld(model, params);

    CHECK_EQ(transformed.f0.size(), static_cast<std::size_t>(params.required_frame));
    CHECK_EQ(transformed.spectrogram.rows(), transformed.f0.size());
    CHECK_EQ(transformed.aperiodicity.rows(), transformed.f0.size());
    CHECK_EQ(transformed.x_length, model.x_length);
    CHECK_EQ(transformed.spectrogram[0].size(), static_cast<std::size_t>(model.w_length));
    CHECK_EQ(transformed.aperiodicity[0].size(), static_cast<std::size_t>(model.w_length));
    CHECK_NEAR(transformed.spectrogram[0][0], 0.1, 1e-12);
    CHECK_NEAR(transformed.aperiodicity[0][0], 0.5, 1e-12);

    for (double value: transformed.f0) {
        CHECK_NEAR(value, 440.0, 1e-9);
    }

    auto bent = params;
    bent.pitch_bend.assign(bent.pitch_bend.size(), 1200);
    const auto bent_model = TransformWorld(model, bent);
    for (double value: bent_model.f0) {
        CHECK_NEAR(value, 880.0, 1e-9);
    }

    // A lowered voice gets the strong low harmonics and the softer treble of
    // a low voice; one at its own pitch stays bit-exact, and so do consonants.
    auto voiced = make_model();
    voiced.aperiodicity.assign(200, 513, 0.01);
    auto low = params;
    low.target_f0 = 220.0;
    const auto lowered = TransformWorld(voiced, low);
    const auto ratio_db = [](const WorldModel &result, std::size_t bin) {
        return 10.0 * std::log10(result.spectrogram[50][bin] / 0.1);
    };
    CHECK(ratio_db(lowered, 5) > 8.0);
    CHECK_NEAR(ratio_db(lowered, 16), 0.0, 0.5);
    CHECK(ratio_db(lowered, 140) < -3.0);
    CHECK(TransformWorld(voiced, params).spectrogram[50][5] == 0.1);
    auto hissing = make_model();
    hissing.aperiodicity.assign(200, 513, 0.999);
    CHECK_NEAR(ratio_db(TransformWorld(hissing, low), 140), 0.0, 2.1);

    auto short_bend = params;
    short_bend.pitch_bend.assign(2, 0);
    CHECK_EQ(TransformWorld(model, short_bend).f0.size(),
             static_cast<std::size_t>(params.required_frame));

    // A run of unvoiced source frames must stay unvoiced when modulation is
    // zero. pow(0, 0) used to turn them into target-pitch frames.
    auto unvoiced = make_model();
    for (std::size_t i = 0; i < 50; ++i) {
        unvoiced.f0[i] = 0.0;
    }
    auto unvoiced_params = params;
    unvoiced_params.required_frame = 10;
    unvoiced_params.output_samples = 10 * unvoiced_params.pitch_step;
    const auto unvoiced_model = TransformWorld(unvoiced, unvoiced_params);
    for (std::size_t i = 0; i < 10; ++i) {
        CHECK_NEAR(unvoiced_model.f0[i], 0.0, 1e-12);
    }

    // Aperiodicity follows the same interpolation as the spectral envelope.
    auto interpolated = make_model();
    for (std::size_t i = 0; i < interpolated.aperiodicity.rows(); ++i) {
        std::fill(interpolated.aperiodicity[i].begin(), interpolated.aperiodicity[i].end(),
                  i % 2 == 0 ? 0.2 : 0.8);
    }
    auto ap_params = params;
    ap_params.base_length = 0.0;
    ap_params.fixed_length = 100.0;
    ap_params.stretch_ratio = 0.5;
    ap_params.required_frame = 4;
    ap_params.output_samples = 4 * ap_params.pitch_step;
    const auto ap_model = TransformWorld(interpolated, ap_params);
    CHECK_NEAR(ap_model.aperiodicity[1][0], 0.5, 1e-12);

    // A sample shifted up more than five semitones gets more harmonic energy
    // and less noise; the source pitch here is 200 Hz and the target is 440.
    auto high_model = make_model();
    high_model.f0.assign(200, 200.0);
    const auto high_transformed = TransformWorld(high_model, params);
    CHECK(high_transformed.spectrogram[0][0] > 0.1);
    CHECK(high_transformed.aperiodicity[0][0] < 0.5);

    // A growl-only style is a post-synthesis shaper; the WORLD model itself
    // stays bit-identical to the natural path.
    auto growl_params = params;
    growl_params.style.start = StyleWeights{0.0, 0.0, 1.0};
    growl_params.style.end = growl_params.style.start;
    const auto growl_model = TransformWorld(model, growl_params);
    CHECK(std::ranges::equal(growl_model.spectrogram[0], transformed.spectrogram[0]));
    CHECK(std::ranges::equal(growl_model.aperiodicity[0], transformed.aperiodicity[0]));

    // Clear lowers the aperiodic share, cry raises harmonic energy.
    auto clear_params = params;
    clear_params.style.start = StyleWeights{1.0, 0.0, 0.0};
    clear_params.style.end = clear_params.style.start;
    const auto clear_model = TransformWorld(model, clear_params);
    CHECK(clear_model.spectrogram[0][0] < transformed.spectrogram[0][0]);
    CHECK(clear_model.aperiodicity[0][0] < transformed.aperiodicity[0][0]);
    CHECK_NEAR(clear_model.aperiodicity[0][0], 0.3212, 1e-3);

    auto cry_params = params;
    cry_params.style.start = StyleWeights{0.0, 1.0, 0.0};
    cry_params.style.end = cry_params.style.start;
    const auto cry_model = TransformWorld(model, cry_params);
    CHECK(cry_model.spectrogram[0][0] > transformed.spectrogram[0][0]);
    CHECK(cry_model.aperiodicity[0][0] < transformed.aperiodicity[0][0]);
    CHECK(cry_model.aperiodicity[0][0] > clear_model.aperiodicity[0][0]);

    // A note that morphs from clear to cry holds the end color after
    // morph_ms, and its midpoint lies between the two steady states.
    auto morph_params = params;
    morph_params.style.start = StyleWeights{1.0, 0.0, 0.0};
    morph_params.style.end = StyleWeights{0.0, 1.0, 0.0};
    morph_params.style.morph_ms = 200.0;
    const auto morph_model = TransformWorld(model, morph_params);
    CHECK_NEAR(morph_model.aperiodicity[0][0], clear_model.aperiodicity[0][0], 1e-12);
    CHECK_NEAR(morph_model.aperiodicity[50][0], cry_model.aperiodicity[0][0], 1e-12);
    CHECK_NEAR(morph_model.aperiodicity[60][0], morph_model.aperiodicity[50][0], 1e-12);

    // The rule for raised notes fades in: a semitone never switches the timbre.
    double previous = 0.5;
    for (int semitone = 1; semitone <= 12; ++semitone) {
        auto raised_params = params;
        raised_params.target_f0 = 440.0 * std::pow(2.0, semitone / 12.0);
        const double noise = TransformWorld(model, raised_params).aperiodicity[0][0];
        CHECK(noise <= previous + 1e-12);
        CHECK(previous - noise < 0.05);
        if (semitone == 2) {
            CHECK_NEAR(noise, 0.5, 1e-12);
        }
        previous = noise;
    }
    CHECK(previous < 0.45);

    return test::finish();
}
