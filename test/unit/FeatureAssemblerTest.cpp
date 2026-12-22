#include "TestSupport.h"

#include <string>
#include <vector>

#include "Assembly/Envelope.h"
#include "Assembly/Timeline.h"
#include "Config/Config.h"
#include "Core/Error.h"
#include "Synthesis/SongRenderer.h"

using namespace lessampler;

int main() {
    CHECK(SongRendererAvailable());

    Config configure;
    configure.neural_model_path = "/nonexistent/lessampler-feature-model.onnx";

    std::vector<TimelineNote> empty;
    bool rejected = false;
    try {
        (void) RenderTimeline(empty, 44100, 0.99, false, configure);
    } catch (const parameter_error &) {
        rejected = true;
    }
    CHECK(rejected);

    std::vector<TimelineNote> one{
            TimelineNote{"/tmp/lessampler-missing-feature.wav", 0.0, 0.0, 100.0, Envelope::Default()}};
    configure.neural_model_path.clear();
    rejected = false;
    try {
        (void) RenderTimeline(one, 44100, 0.99, false, configure);
    } catch (const parameter_error &) {
        rejected = true;
    }
    CHECK(rejected);

    return test::finish();
}
