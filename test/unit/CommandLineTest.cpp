#include "TestSupport.h"

#include <string_view>
#include <vector>

#include "App/CommandLine.h"

using namespace lessampler;

namespace {

    Command parse(std::vector<std::string_view> args) {
        args.insert(args.begin(), "lessampler");
        return ParseCommand(args);
    }

}// namespace

int main() {
    CHECK(parse({}) == Command::help);
    CHECK(parse({"--help"}) == Command::help);
    CHECK(parse({"-V"}) == Command::version);
    CHECK(parse({"bank"}) == Command::model_voicebank);
    CHECK(parse({"in.wav", "out.wav"}) == Command::help);
    CHECK(parse({"in.wav", "out.wav", "A4"}) == Command::render_note);
    CHECK(parse(std::vector<std::string_view>(13, "0")) == Command::render_note);
    CHECK(parse(std::vector<std::string_view>(15, "0")) == Command::wavtool);

    CHECK(parse({"--plan", "plan.toml"}) == Command::wavtool_plan);
    CHECK(parse({"--plan"}) == Command::wavtool_usage);
    CHECK(parse({"--polish", "in.wav", "out.wav"}) == Command::polish);
    CHECK(parse({"--polish", "in.wav", "out.wav", "warm"}) == Command::polish);
    CHECK(parse({"--polish", "in.wav"}) == Command::usage);
    CHECK(parse({"--feature-plan", "plan.toml"}) == Command::feature_plan);
    CHECK(parse({"--feature-plan"}) == Command::usage);
    CHECK(parse({"--f0", "in.wav", "out.csv"}) == Command::export_f0);
    CHECK(parse({"--f0", "in.wav"}) == Command::usage);

    return test::finish();
}
