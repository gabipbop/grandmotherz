#include "DSP/Pitch.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace gmz::dsp;

TEST_CASE("1 V/oct : le do central vaut 0 V et chaque octave 1 V", "[pitch]")
{
    REQUIRE(noteToVolts(60) == 0.0f);
    REQUIRE(noteToVolts(72) == 1.0f);
    REQUIRE(noteToVolts(36) == -2.0f);
}

TEST_CASE("Le la 440 tombe juste", "[pitch]")
{
    REQUIRE(voltsToHz(noteToVolts(69)) == Catch::Approx(440.0f).epsilon(1e-5));
    REQUIRE(std::abs(centsBetween(voltsToHz(noteToVolts(69)), 440.0f)) < 0.01f);
}

TEST_CASE("Hz et volts sont réciproques", "[pitch]")
{
    for (float hz : {27.5f, 110.0f, 1000.0f, 12345.0f})
        REQUIRE(voltsToHz(hzToVolts(hz)) == Catch::Approx(hz).epsilon(1e-5));
}
