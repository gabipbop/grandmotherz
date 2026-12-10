#pragma once

#include "Calibration.h"
#include "DSP/Utilities.h"

#include <cmath>

// Mixeur (§5) : trois niveaux (OSC 1, OSC 2, NOISE), couplé DC, saturant.
// Le gain d'une voie est réglé pour qu'un VCO seul (±5 V) atteigne le coude de saturation à 13 h (H11) :
// linéaire en dessous, compression douce au-delà, overdrive franc quand plusieurs voies sont à fond.
// Une légère asymétrie ajoute des harmoniques paires.
namespace gmz::dsp
{
struct Mixer
{
    // Courbe de transfert normalisée (1 = coude). Linéaire jusqu'au coude, puis tanh, avec un décalage
    // d'asymétrie retranché pour que 0 donne 0.
    static float saturate(float u) noexcept
    {
        const auto curve = [](float x) noexcept
        {
            const float a = std::abs(x);
            if (a <= 1.0f)
                return x;
            const float s = cal::mixerSaturationSoftness;
            return std::copysign(1.0f + s * std::tanh((a - 1.0f) / s), x);
        };
        return curve(u + cal::mixerAsymmetry) - curve(cal::mixerAsymmetry);
    }

    // Entrées en volts (±5 V pour un VCO), niveaux 0..1, sortie en volts.
    static float processSample(float osc1, float osc2, float noise, float level1, float level2,
                               float levelNoise) noexcept
    {
        constexpr float knee = 5.0f; // volts au coude
        const float gain = 1.0f / cal::mixerLinearTravel;
        const float sum = (osc1 * level1 + osc2 * level2 + noise * levelNoise) * gain;
        return knee * saturate(sum / knee);
    }
};
} // namespace gmz::dsp
