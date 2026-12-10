#pragma once

#include "Calibration.h"

#include <algorithm>
#include <cmath>

// Glide (§3.2) sur la tension clavier, en volts (1 V/oct).
//  - LCR : vitesse constante, GLIDE = temps pour une octave (le temps dépend de l'intervalle).
//  - LCT : temps constant, GLIDE = durée de la transition quel que soit l'intervalle.
//  - EXP : portamento exponentiel, GLIDE = temps pour couvrir 99 % de l'écart.
// Gated Glide (défaut) : le glide n'avance que tant que la touche est tenue (H2 : il se fige au relâché).
namespace gmz::dsp
{
enum class GlideType
{
    lcr,
    lct,
    exp
};

class Glide
{
public:
    // Knob 0..1 → secondes ; 0 = pas de glide.
    static float secondsForKnob(float knob) noexcept
    {
        if (knob <= 0.0f)
            return 0.0f;
        const float k = std::min(knob, 1.0f);
        return cal::glideMinSeconds * std::pow(cal::glideMaxSeconds / cal::glideMinSeconds, k);
    }

    void prepare(double sampleRate) noexcept { sr = static_cast<float>(sampleRate); }
    void setType(GlideType t) noexcept { type = t; }
    void setTime(float seconds) noexcept { time = std::max(0.0f, seconds); }

    // Saute directement à la tension (première note, glide coupé).
    void jumpTo(float volts) noexcept
    {
        current = target = volts;
        step = 0.0f;
    }

    // Nouvelle note : départ du glide depuis la hauteur courante.
    void glideTo(float volts) noexcept
    {
        target = volts;
        if (time <= 0.0f)
        {
            current = target;
            step = 0.0f;
            return;
        }
        const float samples = time * sr;
        switch (type)
        {
        case GlideType::lcr:
            step = 1.0f / samples;
            break; // 1 V par GLIDE
        case GlideType::lct:
            step = std::abs(target - current) / samples;
            break; // durée fixe
        case GlideType::exp:
            step = 1.0f - std::exp(-std::log(100.0f) / samples);
            break;
        }
    }

    float processSample(bool advance) noexcept
    {
        if (!advance || current == target)
            return current;
        if (type == GlideType::exp)
        {
            current += (target - current) * step;
            if (std::abs(target - current) < 1.0e-6f)
                current = target;
        }
        else
        {
            const float d = target - current;
            current = std::abs(d) <= step ? target : current + std::copysign(step, d);
        }
        return current;
    }

    float value() const noexcept { return current; }

private:
    GlideType type = GlideType::lcr;
    float sr = 48000.0f;
    float time = 0.0f;
    float current = 0.0f;
    float target = 0.0f;
    float step = 0.0f;
};
} // namespace gmz::dsp
