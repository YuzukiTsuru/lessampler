#include "TestSupport.h"

#include "Host/Resampler/NoteName.h"

using namespace lessampler;

int main() {
    const auto a4 = NoteFrequency("A4");
    REQUIRE(a4.has_value());
    CHECK_NEAR(*a4, 440.0, 1e-9);

    const auto a_sharp_3 = NoteFrequency("A#3");
    REQUIRE(a_sharp_3.has_value());
    CHECK_NEAR(*a_sharp_3, 233.08188075904496, 1e-9);

    const auto c4 = NoteFrequency("C4");
    REQUIRE(c4.has_value());
    CHECK_NEAR(*c4, 261.6255653005986, 1e-9);

    CHECK(!NoteFrequency("").has_value());
    CHECK(!NoteFrequency("H4").has_value());
    CHECK(!NoteFrequency("C#").has_value());
    CHECK(!NoteFrequency("E#4").has_value());

    return test::finish();
}
