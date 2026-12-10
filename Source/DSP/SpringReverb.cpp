#include "DSP/SpringReverb.h"

#include "Calibration.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gmz::dsp
{
// --- Cascade d'allpass ---------------------------------------------------------------------------------

void SpringReverb::AllpassCascade::prepare(int sections, int stretch, float coeff)
{
    m = std::max(1, sections);
    k = std::max(1, stretch);
    a = coeff;
    state.assign(static_cast<std::size_t>(m * k), 0.0f);
    index = 0;
}

void SpringReverb::AllpassCascade::reset() noexcept
{
    std::fill(state.begin(), state.end(), 0.0f);
    index = 0;
}

// Forme directe II : v[n] = x[n] − a·v[n−K] ; y[n] = a·v[n] + v[n−K].
float SpringReverb::AllpassCascade::process(float x) noexcept
{
    float* row = state.data() + static_cast<std::ptrdiff_t>(index) * m;
    for (int i = 0; i < m; ++i)
    {
        const float old = row[i];
        const float v = x - a * old;
        x = a * v + old;
        row[i] = v;
    }
    if (++index == k)
        index = 0;
    return x;
}

// --- Ligne à retard ------------------------------------------------------------------------------------

void SpringReverb::Delay::prepare(int maxSamples)
{
    int size = 1;
    while (size < maxSamples + 4)
        size <<= 1;
    buffer.assign(static_cast<std::size_t>(size), 0.0f);
    mask = size - 1;
    writeIndex = 0;
}

void SpringReverb::Delay::reset() noexcept
{
    std::fill(buffer.begin(), buffer.end(), 0.0f);
    writeIndex = 0;
}

void SpringReverb::Delay::write(float x) noexcept
{
    buffer[static_cast<std::size_t>(writeIndex)] = x;
    writeIndex = (writeIndex + 1) & mask;
}

// Échantillon écrit il y a `delaySamples` (≥ 1) écritures.
float SpringReverb::Delay::read(float delaySamples) const noexcept
{
    const float d = std::max(1.0f, delaySamples);
    const auto whole = static_cast<int>(d);
    const float frac = d - static_cast<float>(whole);
    const float x0 = buffer[static_cast<std::size_t>((writeIndex - whole) & mask)];
    const float x1 = buffer[static_cast<std::size_t>((writeIndex - whole - 1) & mask)];
    return x0 + frac * (x1 - x0);
}

// --- Boucles et ressorts ---------------------------------------------------------------------------------

// Une boucle : entrée + retour → dispersion → absorption → ligne ; sortie prise à mi-chemin (trajet).
float SpringReverb::Loop::process(float x, float modSamples) noexcept
{
    const float back = line.read(length + modSamples);
    const float y = dispersion.process(x + gain * back);
    const auto f = absorption.process(y);
    line.write(highPass ? f.hp : f.lp);
    return line.read(0.5f * length + 0.5f * modSamples);
}

float SpringReverb::Spring::process(float x) noexcept
{
    modPhase += modInc;
    if (modPhase >= 1.0)
        modPhase -= 1.0;
    const auto mod = static_cast<float>(std::sin(2.0 * std::numbers::pi * modPhase)) * modDepth;
    return low.process(x, mod) + cal::springHighLevel * high.process(x, mod * cal::springHighDelayRatio);
}

void SpringReverb::prepareSpring(Spring& s, float delaySeconds, float dispersion, float modHz)
{
    const auto stretch = std::max(1, static_cast<int>(std::lround(sr / (2.0 * cal::springTransitionHz))));
    s.modDepth = static_cast<float>(cal::springModSeconds * sr);
    s.modInc = modHz / sr;
    s.modPhase = 0.0;

    // Gain de boucle pour atteindre le T60 voulu : −60 dB après T60 / aller-retour passages.
    const auto loopGain = [](float seconds, float t60)
    { return static_cast<float>(std::pow(10.0, -3.0 * seconds / t60)); };

    s.low.length = static_cast<float>(delaySeconds * sr);
    s.low.gain = loopGain(delaySeconds, cal::springT60Seconds);
    s.low.highPass = false;
    s.low.dispersion.prepare(cal::springLowSections, stretch, dispersion);
    s.low.absorption.prepare(sr);
    s.low.absorption.setParams(cal::springTransitionHz, 0.707f);
    s.low.line.prepare(static_cast<int>(s.low.length + 2.0f * s.modDepth) + 2);

    const float highSeconds = delaySeconds * cal::springHighDelayRatio;
    s.high.length = static_cast<float>(highSeconds * sr);
    s.high.gain = loopGain(highSeconds, cal::springHighT60Seconds);
    s.high.highPass = true;
    s.high.dispersion.prepare(cal::springHighSections, 1, cal::springHighDispersion);
    s.high.absorption.prepare(sr);
    s.high.absorption.setParams(cal::springTransitionHz, 0.707f);
    s.high.line.prepare(static_cast<int>(s.high.length + 2.0f * s.modDepth) + 2);
}

// --- Cuve ------------------------------------------------------------------------------------------------

void SpringReverb::prepare(double sampleRate)
{
    sr = sampleRate;
    for (auto* f : {&preLow, &preHigh, &postLow, &postHigh})
        f->prepare(sr);
    preLow.setParams(cal::springPreLowHz, 0.707f);
    preHigh.setParams(cal::springPreHighHz, 0.707f);
    postLow.setParams(cal::springPostLowHz, 0.707f);
    postHigh.setParams(cal::springPostHighHz, 0.707f);
    prepareSpring(a, cal::springDelaySecondsA, cal::springDispersionA, cal::springModHzA);
    prepareSpring(b, cal::springDelaySecondsB, cal::springDispersionB, cal::springModHzB);
    shockLength = std::max(1, static_cast<int>(cal::springShockSeconds * sr));
    reset();
}

void SpringReverb::reset() noexcept
{
    for (auto* f : {&preLow, &preHigh, &postLow, &postHigh})
        f->reset();
    for (auto* s : {&a, &b})
    {
        for (auto* l : {&s->low, &s->high})
        {
            l->dispersion.reset();
            l->absorption.reset();
            l->line.reset();
        }
        s->modPhase = 0.0;
    }
    shockRemaining = 0;
}

void SpringReverb::shock() noexcept
{
    shockRemaining = shockLength;
}

float SpringReverb::processSample(float volts) noexcept
{
    // Transducteur d'entrée puis driver (tensions ramenées à ±1 autour de springDriveVolts).
    const float band = preHigh.process(preLow.process(volts).hp).lp / cal::springDriveVolts;
    const float drive = cal::springDriveAmount;
    float x = std::tanh(drive * band) / drive;

    // Choc : bruit large bande à décroissance rapide, directement dans les ressorts.
    if (shockRemaining > 0)
    {
        const float env = static_cast<float>(shockRemaining) / static_cast<float>(shockLength);
        x += env * env * shockNoise.bipolar() * cal::springShockVolts / cal::springDriveVolts;
        --shockRemaining;
    }

    const float wet = 0.5f * (a.process(x) + b.process(x));
    const float picked = postHigh.process(postLow.process(wet).hp).lp;
    return picked * cal::springDriveVolts * cal::springWetGain;
}
} // namespace gmz::dsp
