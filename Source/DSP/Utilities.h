#pragma once

#include "Calibration.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

// Petites briques partagées : générateur aléatoire, lisseur, filtres 1 pôle, écrêtage doux,
// et les deux utilitaires du panneau (HIGH PASS et ATTENUATOR, §11).
namespace gmz::dsp
{
// xorshift32 : déterministe, sans allocation, une graine par voix et par usage.
class Rng
{
public:
    explicit Rng(uint32_t seed = 0x9E3779B9u) noexcept : state(seed == 0 ? 0x9E3779B9u : seed) {}

    uint32_t next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    // Uniforme dans [-1, 1).
    float bipolar() noexcept { return static_cast<float>(next() >> 8) * (2.0f / 16777216.0f) - 1.0f; }

private:
    uint32_t state;
};

// Coefficient d'un pôle réel pour une constante de temps donnée.
inline float onePoleCoeff(double seconds, double sampleRate) noexcept
{
    return seconds <= 0.0 ? 1.0f : static_cast<float>(1.0 - std::exp(-1.0 / (seconds * sampleRate)));
}

// Lisseur de paramètre (1 pôle).
class Smoother
{
public:
    void prepare(double sampleRate, float seconds = cal::paramSmoothingSeconds) noexcept
    {
        coeff = onePoleCoeff(seconds, sampleRate);
    }
    void snap(float v) noexcept { value = v; }
    float process(float target) noexcept
    {
        value += coeff * (target - value);
        return value;
    }
    float current() const noexcept { return value; }

private:
    float coeff = 1.0f;
    float value = 0.0f;
};

// Filtre 1 pôle TPT (trapézoïdal) : passe-bas et passe-haut à partir du même état.
class OnePole
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr = sampleRate;
        reset();
    }
    void reset() noexcept { s = 0.0f; }
    void setCutoff(float hz) noexcept
    {
        const double f = std::clamp(static_cast<double>(hz), 0.1, 0.45 * sr);
        const double w = std::tan(std::numbers::pi * f / sr);
        g = static_cast<float>(w / (1.0 + w));
    }
    float lowpass(float x) noexcept
    {
        const float v = (x - s) * g;
        const float y = v + s;
        s = y + v;
        return y;
    }
    float highpass(float x) noexcept { return x - lowpass(x); }

private:
    double sr = 48000.0;
    float g = 0.0f;
    float s = 0.0f;
};

// Filtre d'état variable TPT (Zavalishin), 2 pôles : passe-bas, passe-bande et passe-haut simultanés.
class Svf
{
public:
    struct Out
    {
        float lp, bp, hp;
    };

    void prepare(double sampleRate) noexcept
    {
        sr = sampleRate;
        reset();
    }
    void reset() noexcept { ic1 = ic2 = 0.0f; }
    void setParams(float hz, float q) noexcept
    {
        const double f = std::clamp(static_cast<double>(hz), 1.0, 0.45 * sr);
        const double g = std::tan(std::numbers::pi * f / sr);
        k = 1.0f / std::max(q, 0.05f);
        a1 = static_cast<float>(1.0 / (1.0 + g * (g + static_cast<double>(k))));
        a2 = static_cast<float>(g) * a1;
        a3 = static_cast<float>(g) * a2;
    }
    Out process(float x) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return {v2, v1, x - k * v1 - v2};
    }

private:
    double sr = 48000.0;
    float k = 1.414f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
};

// Écrêtage doux : linéaire jusqu'au coude, puis tend vers 1 sans jamais le dépasser.
inline float softClip(float x, float knee) noexcept
{
    const float a = std::abs(x);
    if (a <= knee)
        return x;
    const float room = 1.0f - knee;
    const float y = knee + room * std::tanh((a - knee) / room);
    return std::copysign(y, x);
}

// HIGH PASS des utilitaires : 1 pôle, 6 dB/oct, coupure H10 (20 Hz → 5 kHz, knob exponentiel).
class HighPass
{
public:
    static float cutoffForKnob(float knob) noexcept
    {
        const float k = std::clamp(knob, 0.0f, 1.0f);
        return cal::hpfMinHz * std::pow(cal::hpfMaxHz / cal::hpfMinHz, k);
    }
    void prepare(double sampleRate) noexcept { filter.prepare(sampleRate); }
    void reset() noexcept { filter.reset(); }
    void setCutoff(float hz) noexcept { filter.setCutoff(hz); }
    float processSample(float volts) noexcept { return filter.highpass(volts); }

private:
    OnePole filter;
};

// ATTENUATOR bipolaire : centre = 0, à fond = ±1. Sans câble, l'entrée vaut +8 V (source DC réglable).
struct Attenuator
{
    static float processSample(float amount, float inVolts = cal::attenuatorNormalVolts) noexcept
    {
        return std::clamp(amount, -1.0f, 1.0f) * inVolts;
    }
};
} // namespace gmz::dsp
