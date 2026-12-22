#include "TestSupport.h"

#include <array>
#include <string_view>

#include "Audio/AudioInfo.h"
#include "Host/Resampler/NoteParamsBuilder.h"
#include "Host/Resampler/ResamplerProtocol.h"

using namespace lessampler;

int main() {
    const AudioInfo info{44100, 44100, 5.0};

    std::array<std::string_view, 14> args{
            "lessampler", "in.wav", "out.wav", "A4", "100", "", "0", "1000",
            "100", "0", "100", "0", "!120", ""};

    const auto params = BuildNoteParams(ResamplerProtocol::Parse(args), info);
    CHECK_NEAR(params.target_f0, 440.0, 1e-9);
    CHECK_EQ(params.output_samples, 44101);
    CHECK_EQ(params.pitch_step, 230);
    CHECK_EQ(params.pitch_bend.size(), static_cast<std::size_t>(193));
    for (int value: params.pitch_bend) {
        CHECK_EQ(value, 0);
    }
    CHECK_EQ(params.required_frame, 201);

    args[5] = "C50G25";
    const auto styled_para = BuildNoteParams(ResamplerProtocol::Parse(args), info);
    CHECK(styled_para.style.from_flags);
    CHECK_NEAR(styled_para.style.start.clear, 0.5, 1e-12);
    CHECK_NEAR(styled_para.style.start.growl, 0.25, 1e-12);

    args[13] = "1E#4#";
    const auto bent_para = BuildNoteParams(ResamplerProtocol::Parse(args), info);
    REQUIRE(bent_para.pitch_bend.size() >= 5);
    for (std::size_t i = 0; i < 5; ++i) {
        CHECK_EQ(bent_para.pitch_bend[i], -700);
    }
    for (std::size_t i = 5; i < bent_para.pitch_bend.size(); ++i) {
        CHECK_EQ(bent_para.pitch_bend[i], 0);
    }

    args[8] = "100000";
    CHECK_NEAR(BuildNoteParams(ResamplerProtocol::Parse(args), info).fixed_length, 1000.0, 1e-9);

    return test::finish();
}
