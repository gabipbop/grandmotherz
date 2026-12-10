#pragma once

#include "Calibration.h"
#include "DSP/Utilities.h"

#include <algorithm>
#include <cmath>

// VCO (§4) : triangle, dent de scie, carré, impulsion étroite, anti-repliement PolyBLEP (sauts) et
// PolyBLAMP (cassures de pente), sync dur avec correction au reset. Inspiré de `Oscillator.h` de TORO.
//
// Chaque discontinuité est localisée dans l'intervalle entre deux échantillons (instant fractionnaire),
// puis corrigée sur l'échantillon d'avant et celui d'après : la sortie a donc un échantillon de retard,
// le même pour tous les VCO (le sync reste aligné). Le VCO tourne librement : les notes ne remettent
// jamais sa phase à zéro. Sortie ±1 (le moteur la met à l'échelle ±5 V), avec la bande passante finie et
// le couplage AC mesurés sur le hardware (constantes dans Calibration.h).
namespace gmz::dsp
{
enum class Wave
{
    triangle,
    saw,
    square,
    pulse
};

class Vco
{
public:
    void prepare(double sampleRate, double initialPhase = 0.0) noexcept
    {
        bandwidth.prepare(sampleRate);
        bandwidth.setCutoff(cal::vcoBandwidthHz);
        acCoupling.prepare(sampleRate);
        acCoupling.setCutoff(cal::vcoAcCouplingHz);
        phase = initialPhase - std::floor(initialPhase);
        pending = valueRight(phase);
    }

    void setWave(Wave shape) noexcept { wave = shape; }
    Wave getWave() const noexcept { return wave; }

    // Rapport cyclique de base de la forme courante (carré 50 %, impulsion H3).
    float baseWidth() const noexcept { return wave == Wave::pulse ? cal::narrowPulseWidth : 0.5f; }

    // Avance d'un échantillon.
    //  dt     : incrément de phase (f / fs), borné à 0,45
    //  width  : rapport cyclique (carré et impulsion seulement), borné à 5–95 %
    //  syncAt : instant du reset dans l'intervalle [0, 1) (sync dur), ou < 0 si aucun
    // Après l'appel, wrapTime() donne l'instant où la phase a bouclé (ou -1), pour synchroniser un autre VCO.
    float processSample(double dt, float width = 0.5f, double syncAt = -1.0) noexcept
    {
        dt = std::clamp(dt, 0.0, 0.45);
        w = std::clamp(static_cast<double>(width), static_cast<double>(cal::minPulseWidth),
                       static_cast<double>(cal::maxPulseWidth));
        prevCorrection = currCorrection = 0.0;
        wrap = -1.0;

        double p = phase;
        double t = 0.0;
        bool syncPending = syncAt >= 0.0 && syncAt < 1.0;
        for (int guard = 0; guard < 8; ++guard)
        {
            double target = 1.0;
            if ((wave == Wave::square || wave == Wave::pulse) && p < w)
                target = w;
            else if (wave == Wave::triangle && p < 0.5)
                target = 0.5;
            const double tNext = dt > 0.0 ? t + (target - p) / dt : 2.0;

            if (syncPending && syncAt <= tNext)
            {
                const double before = std::min(p + (syncAt - t) * dt, 1.0);
                addEvent(valueRight(0.0) - valueLeft(before), (slopeRight(0.0) - slopeLeft(before)) * dt,
                         syncAt);
                p = 0.0;
                t = syncAt;
                syncPending = false;
                continue;
            }
            if (tNext >= 1.0)
            {
                p += (1.0 - t) * dt;
                break;
            }
            addEvent(valueRight(target >= 1.0 ? 0.0 : target) - valueLeft(target),
                     (slopeRight(target >= 1.0 ? 0.0 : target) - slopeLeft(target)) * dt, tNext);
            if (target >= 1.0)
            {
                p = 0.0;
                wrap = tNext;
            }
            else
            {
                p = target;
            }
            t = tNext;
        }
        phase = p >= 1.0 ? p - 1.0 : p;

        const auto out = static_cast<float>(pending + prevCorrection);
        pending = valueRight(phase) + currCorrection;
        return acCoupling.highpass(bandwidth.lowpass(out));
    }

    double wrapTime() const noexcept { return wrap; }
    double getPhase() const noexcept { return phase; }

private:
    // Saut h et cassure de pente m (par échantillon) à l'instant tEvent de l'intervalle.
    // Résidus à 2 points : BLEP ±h/2·d², BLAMP m·d³/6, avec d la distance (en échantillons) à l'événement.
    void addEvent(double h, double m, double tEvent) noexcept
    {
        const double after = 1.0 - tEvent; // distance de l'événement à l'échantillon courant
        const double before = tEvent;      // distance de l'échantillon précédent à l'événement
        prevCorrection += 0.5 * h * after * after + m * after * after * after / 6.0;
        currCorrection += -0.5 * h * before * before + m * before * before * before / 6.0;
    }

    static double shapeTriangle(double x) noexcept
    {
        const double b = cal::triangleBulge;
        return x + b * (x - x * x * x);
    }
    static double shapeTriangleSlope(double x) noexcept
    {
        const double b = cal::triangleBulge;
        return 1.0 + b * (1.0 - 3.0 * x * x);
    }

    // Valeur juste après la phase p (p dans [0, 1)).
    double valueRight(double p) const noexcept
    {
        switch (wave)
        {
        case Wave::triangle:
            return shapeTriangle(p < 0.5 ? -1.0 + 4.0 * p : 3.0 - 4.0 * p);
        case Wave::saw:
            return 2.0 * p - 1.0;
        case Wave::square:
        case Wave::pulse:
            return p < w ? 1.0 : -1.0;
        }
        return 0.0;
    }
    // Valeur juste avant la phase p (p dans (0, 1]).
    double valueLeft(double p) const noexcept
    {
        switch (wave)
        {
        case Wave::triangle:
            return shapeTriangle(p <= 0.5 ? -1.0 + 4.0 * p : 3.0 - 4.0 * p);
        case Wave::saw:
            return 2.0 * p - 1.0;
        case Wave::square:
        case Wave::pulse:
            return p <= w ? 1.0 : -1.0;
        }
        return 0.0;
    }
    // Pentes (par unité de phase).
    double slopeRight(double p) const noexcept
    {
        switch (wave)
        {
        case Wave::triangle:
        {
            const double x = p < 0.5 ? -1.0 + 4.0 * p : 3.0 - 4.0 * p;
            return (p < 0.5 ? 4.0 : -4.0) * shapeTriangleSlope(x);
        }
        case Wave::saw:
            return 2.0;
        case Wave::square:
        case Wave::pulse:
            return 0.0;
        }
        return 0.0;
    }
    double slopeLeft(double p) const noexcept
    {
        switch (wave)
        {
        case Wave::triangle:
        {
            const double x = p <= 0.5 ? -1.0 + 4.0 * p : 3.0 - 4.0 * p;
            return (p <= 0.5 ? 4.0 : -4.0) * shapeTriangleSlope(x);
        }
        case Wave::saw:
            return 2.0;
        case Wave::square:
        case Wave::pulse:
            return 0.0;
        }
        return 0.0;
    }

    Wave wave = Wave::saw;
    double phase = 0.0;
    double w = 0.5;
    double pending = 0.0;
    double prevCorrection = 0.0;
    double currCorrection = 0.0;
    double wrap = -1.0;
    OnePole bandwidth;
    OnePole acCoupling;
};
} // namespace gmz::dsp
