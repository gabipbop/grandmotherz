#pragma once

#include "Calibration.h"

#include <algorithm>
#include <cmath>
#include <iterator>

// ADSR analogique (§7), reprise de `toro/src/dsp/Envelope.h` (voir DECISIONS.md) et adaptée :
//  - attaque : charge RC vers une cible au-dessus de 1, qui s'arrête en franchissant 1 ; `attack` est le
//    temps pour y arriver ;
//  - decay : approche exponentielle du sustain tant que le gate est tenu, `decay` couvre 99 % de l'écart ;
//  - release : chute exponentielle, `release` est le temps pour perdre 40 dB.
// Un lissage très court arrondit les coins pour que l'attaque de 2 ms ne claque pas. Un nouveau gate
// pendant que l'enveloppe sonne relance l'attaque depuis le niveau courant. Sortie 0..1 (×8 V = +ENV).
namespace gmz::dsp
{
class Adsr
{
public:
    // Loi des knobs ATTACK / DECAY / RELEASE (H6) : log-linéaire entre les points mesurés.
    static float secondsForKnob(float knob) noexcept
    {
        const float k = std::clamp(knob, 0.0f, 1.0f);
        constexpr auto n = std::size(cal::envLawTravel);
        std::size_t i = 1;
        while (i < n - 1 && k > cal::envLawTravel[i])
            ++i;
        const double x0 = cal::envLawTravel[i - 1], x1 = cal::envLawTravel[i];
        const double t0 = cal::envLawSeconds[i - 1], t1 = cal::envLawSeconds[i];
        return static_cast<float>(t0 * std::pow(t1 / t0, (k - x0) / (x1 - x0)));
    }

    static float knobForSeconds(float seconds) noexcept
    {
        constexpr auto n = std::size(cal::envLawSeconds);
        const float s = std::clamp(seconds, cal::envLawSeconds[0], cal::envLawSeconds[n - 1]);
        std::size_t i = 1;
        while (i < n - 1 && s > cal::envLawSeconds[i])
            ++i;
        const double x0 = cal::envLawTravel[i - 1], x1 = cal::envLawTravel[i];
        const double t0 = cal::envLawSeconds[i - 1], t1 = cal::envLawSeconds[i];
        return static_cast<float>(x0 + (x1 - x0) * std::log(s / t0) / std::log(t1 / t0));
    }

    void prepare(double sampleRate) noexcept
    {
        sr = sampleRate;
        smoothCoeff = static_cast<float>(1.0 - std::exp(-1.0 / (smoothingSeconds * sr)));
        attackSeconds = decaySeconds = releaseSeconds = -1.0f;
        setParams(0.005f, 0.4f, 0.6f, 0.3f);
        reset();
    }

    void reset() noexcept
    {
        stage = Stage::idle;
        level = smoothed = 0.0f;
    }

    void setParams(float attack, float decay, float sustainLevel, float release) noexcept
    {
        sustain = std::clamp(sustainLevel, 0.0f, 1.0f);
        if (attack != attackSeconds)
        {
            attackSeconds = attack;
            const double tau = attack / std::log(attackTarget / (attackTarget - 1.0));
            attackCoeff = static_cast<float>(1.0 - std::exp(-1.0 / (tau * sr)));
        }
        if (decay != decaySeconds)
        {
            decaySeconds = decay;
            decayCoeff = static_cast<float>(std::exp(-1.0 / (decay / std::log(100.0) * sr)));
        }
        if (release != releaseSeconds)
        {
            releaseSeconds = release;
            releaseCoeff = static_cast<float>(std::exp(-1.0 / (release / std::log(100.0) * sr)));
        }
    }

    void gateOn() noexcept { stage = Stage::attack; }

    void gateOff() noexcept
    {
        if (stage != Stage::idle)
            stage = Stage::release;
    }

    bool isIdle() const noexcept { return stage == Stage::idle && smoothed == 0.0f; }

    float processSample() noexcept
    {
        switch (stage)
        {
        case Stage::attack:
            level += (static_cast<float>(attackTarget) - level) * attackCoeff;
            if (level >= 1.0f)
            {
                level = 1.0f;
                stage = Stage::decay;
            }
            break;
        case Stage::decay:
            level = sustain + (level - sustain) * decayCoeff;
            break;
        case Stage::release:
            level *= releaseCoeff;
            if (level < idleThreshold)
            {
                level = 0.0f;
                stage = Stage::idle;
            }
            break;
        case Stage::idle:
            break;
        }
        smoothed += smoothCoeff * (level - smoothed);
        if (stage == Stage::idle && smoothed < idleThreshold)
            smoothed = 0.0f;
        return smoothed;
    }

private:
    enum class Stage
    {
        idle,
        attack,
        decay,
        release
    };

    static constexpr double attackTarget = 1.2;
    static constexpr double smoothingSeconds = 0.0005;
    static constexpr float idleThreshold = 1.0e-5f; // −100 dB

    double sr = 48000.0;
    Stage stage = Stage::idle;
    float level = 0.0f, smoothed = 0.0f, sustain = 1.0f;
    float attackSeconds = -1.0f, decaySeconds = -1.0f, releaseSeconds = -1.0f;
    float attackCoeff = 0.1f, decayCoeff = 0.999f, releaseCoeff = 0.999f, smoothCoeff = 0.1f;
};
} // namespace gmz::dsp
