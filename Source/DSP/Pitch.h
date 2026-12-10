#pragma once

#include <cmath>

// Conversions de hauteur, standard 1 V/oct. Le do central (note MIDI 60) vaut 0 V.
namespace gmz::dsp
{
inline constexpr float middleCHz = 261.6255653f;

constexpr float noteToVolts(int midiNote) noexcept
{
    return static_cast<float>(midiNote - 60) / 12.0f;
}

inline float voltsToHz(float volts) noexcept
{
    return middleCHz * std::exp2(volts);
}

inline float hzToVolts(float hz) noexcept
{
    return std::log2(hz / middleCHz);
}

// Écart en cents entre deux fréquences (positif si a est plus aiguë que b).
inline float centsBetween(float a, float b) noexcept
{
    return 1200.0f * std::log2(a / b);
}
} // namespace gmz::dsp
