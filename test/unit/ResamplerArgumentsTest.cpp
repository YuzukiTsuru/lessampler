#include "TestSupport.h"

#include <array>
#include <span>
#include <string_view>

#include "Core/Error.h"
#include "Host/Resampler/ResamplerProtocol.h"

using namespace lessampler;

int main() {
    const std::array<std::string_view, 14> args{
            "lessampler", "in.wav", "out.wav", "A4", "100", "", "0", "1000",
            "100", "0", "100", "0", "!120", ""};

    const auto parsed = ResamplerProtocol::Parse(args);
    CHECK_EQ(parsed.input_file_name, "in.wav");
    CHECK_EQ(parsed.output_file_name, "out.wav");
    CHECK_NEAR(parsed.target_f0, 440.0, 1e-9);
    CHECK_NEAR(parsed.velocity, 1.0, 1e-9);
    CHECK_NEAR(parsed.volume, 1.0, 1e-9);
    CHECK_EQ(parsed.tempo, 120);
    CHECK(parsed.has_pitch_bend);

    const auto minimal = ResamplerProtocol::Parse(std::span(args).first(4));
    CHECK_NEAR(minimal.velocity, 1.0, 1e-9);
    CHECK_EQ(minimal.tempo, 120);
    CHECK(!minimal.has_pitch_bend);

    bool rejected = false;
    try {
        (void) ResamplerProtocol::Parse(std::span(args).first(3));
    } catch (const parameter_error &) {
        rejected = true;
    }
    CHECK(rejected);

    return test::finish();
}
