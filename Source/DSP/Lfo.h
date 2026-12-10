#pragma once

#include "Calibration.h"
#include "DSP/Utilities.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

// LFO de la section MODULATION (§10) : sinus, dent de scie (descendante), rampe (montante), carré, en ±5 V
// (WAVE OUT, 10 V crête à crête). RATE 0,07 Hz → 1,3 kHz, RATE IN en 1 V/oct. Il monte en audio : les sauts
// de la scie, de la rampe et du carré sont corrigés par PolyBLEP. SYNC IN : un front montant au-dessus de
// ~1 V remet la phase au début du cycle. S/H : le bruit est échantillonné à chaque début de cycle (y compris
// après un reset par SYNC IN) et tenu jusqu'au suivant.
//
// Début de cycle (phase 0) : sinus à 0 V en montée, scie en haut (+5 V), rampe en bas (−5 V), carré en haut.
namespace gmz::dsp
{
enum class LfoWave
{
    sine,
    saw,  // descendante (H9)
    ramp, // montante (H9)
    square
};

class Lfo
{
public:
    // Loi exponentielle du knob RATE (0..1).
    static float rateForKnob(float knob) noexcept
    {
        const float k = std::clamp(knob, 0.0f, 1.0f);
        return cal::lfoRateMinHz * std::pow(cal::lfoRateMaxHz / cal::lfoRateMinHz, k);
    }

    void prepare(double sampleRate, uint32_t seed = 0x5EEDu) noexcept
    {
        sr = sampleRate;
        noise = Rng{seed};
        reset();
    }

    // Phase au début du cycle, nouveau S/H.
    void reset() noexcept
    {
        phase = 0.0;
        syncHigh = false;
        newCycle();
        out = static_cast<float>(cal::lfoPeakVolts * valueAt(0.0));
    }

    void setWave(LfoWave w) noexcept { wave = w; }

    // Avance d'un échantillon et rend WAVE OUT en volts (±5 V).
    //  hz          : fréquence (RATE, déjà sommé avec RATE IN)
    //  syncInVolts : tension sur SYNC IN (0 V sans câble)
    float processSample(double hz, float syncInVolts = 0.0f) noexcept
    {
        started = false;
        // Front montant sur SYNC IN (avec hystérésis) : retour au début du cycle.
        if (!syncHigh && syncInVolts > cal::lfoSyncThresholdVolts)
        {
            syncHigh = true;
            phase = 0.0;
            newCycle();
        }
        else if (syncHigh && syncInVolts < 0.5f * cal::lfoSyncThresholdVolts)
        {
            syncHigh = false;
        }

        dt = std::clamp(hz / sr, 0.0, 0.45);
        out = static_cast<float>(cal::lfoPeakVolts * shape(phase));
        phase += dt;
        if (phase >= 1.0)
        {
            phase -= 1.0;
            newCycle();
        }
        return out;
    }

    float value() const noexcept { return out; }       // dernier WAVE OUT (V)
    float sampleHold() const noexcept { return held; } // S/H OUT (V)
    bool cycleStarted() const noexcept
    {
        return started;
    } // un cycle a commencé pendant le dernier échantillon
    double getPhase() const noexcept { return phase; }

private:
    void newCycle() noexcept
    {
        held = noise.bipolar() * cal::lfoPeakVolts;
        started = true;
    }

    // Forme idéale à la phase p, ±1.
    double valueAt(double p) const noexcept
    {
        switch (wave)
        {
        case LfoWave::sine:
            return std::sin(2.0 * std::numbers::pi * p);
        case LfoWave::saw:
            return 1.0 - 2.0 * p;
        case LfoWave::ramp:
            return 2.0 * p - 1.0;
        case LfoWave::square:
            return p < 0.5 ? 1.0 : -1.0;
        }
        return 0.0;
    }

    // Résidu PolyBLEP (saut de +1 vers -1 normalisé à 2) autour d'une discontinuité en t = 0.
    double blep(double t) const noexcept
    {
        if (dt <= 0.0)
            return 0.0;
        if (t < dt)
        {
            const double x = t / dt;
            return x + x - x * x - 1.0;
        }
        if (t > 1.0 - dt)
        {
            const double x = (t - 1.0) / dt;
            return x * x + x + x + 1.0;
        }
        return 0.0;
    }

    double shape(double p) const noexcept
    {
        double y = valueAt(p);
        switch (wave)
        {
        case LfoWave::sine:
            break;
        case LfoWave::saw: // saut de −1 à +1 au début du cycle
            y += blep(p);
            break;
        case LfoWave::ramp: // saut de +1 à −1 au début du cycle
            y -= blep(p);
            break;
        case LfoWave::square:
            y += blep(p);
            y -= blep(std::fmod(p + 0.5, 1.0));
            break;
        }
        return y;
    }

    double sr = 192000.0;
    double phase = 0.0;
    double dt = 0.0;
    LfoWave wave = LfoWave::sine;
    Rng noise{0x5EEDu};
    float out = 0.0f;
    float held = 0.0f;
    bool started = false;
    bool syncHigh = false;
};
} // namespace gmz::dsp
