#pragma once

#include "Calibration.h"
#include "DSP/Pitch.h"

#include <algorithm>
#include <cmath>
#include <numbers>

// Filtre passe-bas ladder 4 pôles, 24 dB/oct (§6). Porté de TORO (`toro/src/dsp/LadderFilter.h`, voir
// DECISIONS.md) : topologie ZDF/TPT de Zavalishin (« The Art of VA Filter Design »), tanh à l'entrée de
// chaque étage comme les paires différentielles, boucle de résonance résolue sur la cascade linéarisée
// (pas de retard d'un échantillon) puis passe saturante.
//
// Adaptations : coupure 10 Hz → 20 kHz pilotée en volts (1 V/oct, 0 V = do central), entrée et sortie en
// volts (la paire d'entrée sature quand le mixeur la pousse), seuil d'auto-oscillation H12.
// Pas de compensation de gain : la résonance amincit les basses (gain DC = 1 / (1 + k)).
// L'auto-oscillation commence à k = 4 et sonne à la coupure (le pré-warping TPT la rend juste).
namespace gmz::dsp
{
class Ladder
{
public:
    // RESONANCE 0..1 → gain de boucle k : linéaire jusqu'au seuil critique (k = 4), plus raide ensuite
    // pour que la fin de course donne une auto-oscillation d'amplitude utile.
    static constexpr float feedbackFor(float resonance) noexcept
    {
        const float r = resonance < 0.0f ? 0.0f : (resonance > 1.0f ? 1.0f : resonance);
        constexpr float th = cal::selfOscTravel;
        return r <= th ? 4.0f * r / th : 4.0f + (cal::maxFeedback - 4.0f) * (r - th) / (1.0f - th);
    }

    // Knob CUTOFF 0..1 → Hz (exponentiel, 10 Hz → 20 kHz).
    static float cutoffHzForKnob(float knob) noexcept
    {
        const float k = std::clamp(knob, 0.0f, 1.0f);
        return cal::cutoffMinHz * std::pow(cal::cutoffMaxHz / cal::cutoffMinHz, k);
    }

    void prepare(double sampleRate) noexcept
    {
        sr = sampleRate;
        top = static_cast<float>(std::min<double>(cal::cutoffMaxHz, 0.45 * sr));
        reset();
        setCutoffHz(1000.0f);
        setResonance(0.0f);
    }

    void reset() noexcept { z0 = z1 = z2 = z3 = 0.0f; }

    // Petite impulsion dans la boucle pour que l'auto-oscillation démarre tout de suite.
    void kick() noexcept { z0 += 1.0e-3f; }

    void setCutoffVolts(float volts) noexcept { setCutoffHz(voltsToHz(volts)); }

    void setCutoffHz(float hz) noexcept
    {
        hz = std::clamp(hz, cal::cutoffMinHz, top);
        const double f = std::tan(std::numbers::pi * hz / sr);
        g = static_cast<float>(f / (1.0 + f));
        oneMinusG = 1.0f - g;
        const float g2 = g * g;
        g3 = g2 * g;
        g4 = g2 * g2;
        updateDenominator();
    }

    void setResonance(float resonance) noexcept
    {
        k = feedbackFor(resonance);
        updateDenominator();
    }

    // Entrée et sortie en volts.
    float processSample(float volts) noexcept
    {
        const float x = volts / cal::ladderInputVolts;
        // Prédiction linéaire de la sortie : y4 = G u + S, avec u = x − k y4.
        const float s = oneMinusG * (g3 * z0 + g * g * z1 + g * z2 + z3);
        const float u = (x - k * s) * invDenominator;

        const float v0 = (std::tanh(u) - z0) * g;
        const float y0 = v0 + z0;
        z0 = y0 + v0;

        const float v1 = (std::tanh(y0) - z1) * g;
        const float y1 = v1 + z1;
        z1 = y1 + v1;

        const float v2 = (std::tanh(y1) - z2) * g;
        const float y2 = v2 + z2;
        z2 = y2 + v2;

        const float v3 = (std::tanh(y2) - z3) * g;
        const float y3 = v3 + z3;
        z3 = y3 + v3;

        return y3 * cal::ladderInputVolts;
    }

private:
    void updateDenominator() noexcept { invDenominator = 1.0f / (1.0f + k * g4); }

    double sr = 48000.0;
    float top = cal::cutoffMaxHz;
    float g = 0.1f, oneMinusG = 0.9f, g3 = 0.001f, g4 = 0.0001f;
    float k = 0.0f, invDenominator = 1.0f;
    float z0 = 0.0f, z1 = 0.0f, z2 = 0.0f, z3 = 0.0f;
};
} // namespace gmz::dsp
