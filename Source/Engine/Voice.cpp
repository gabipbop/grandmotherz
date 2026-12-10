#include "Engine/Voice.h"

#include "Calibration.h"
#include "DSP/Mixer.h"
#include "DSP/Pitch.h"

#include <algorithm>
#include <cmath>

namespace gmz
{
void Voice::prepare(double sampleRate, uint32_t seed) noexcept
{
    sr = sampleRate;
    // Phases de départ différentes par voix : les VCO tournent librement, comme sur le hardware.
    dsp::Rng phases{seed * 2654435761u + 17u};
    osc1.prepare(sr, 0.5 * (1.0 + phases.bipolar()));
    osc2.prepare(sr, 0.5 * (1.0 + phases.bipolar()));
    noise = dsp::Rng{seed * 747796405u + 1u};
    variance = dsp::Rng{seed * 2891336453u + 3u};
    for (Drift* d : {&drift1, &drift2})
    {
        d->rng = dsp::Rng{seed * 1103515245u + (d == &drift1 ? 5u : 7u)};
        d->period = static_cast<int>(0.25 * sr); // nouveau pas aléatoire toutes les 250 ms
        d->counter = 0;
        d->coeff = dsp::onePoleCoeff(cal::driftSeconds, sr);
    }
    glide.prepare(sr);
    ladder.prepare(sr);
    env.prepare(sr);
    kbEnv.prepare(sr);
    reset();
}

void Voice::reset() noexcept
{
    ladder.reset();
    env.reset();
    kbEnv.reset();
    note = -1;
    gate = false;
    gapSamples = 0;
    glide.jumpTo(0.0f);
}

void Voice::setEnvelope(float attack, float decay, float sustain, float release) noexcept
{
    env.setParams(attack, decay, sustain, release);
    kbEnv.setParams(cal::envLawSeconds[0], decay, 1.0f, release);
}

void Voice::newVariance(const VoiceSettings& s) noexcept
{
    varianceSemitones =
        s.pitchVarianceCents > 0.0f ? variance.bipolar() * s.pitchVarianceCents / 100.0f : 0.0f;
}

void Voice::glideTo(int newNote, float glideSeconds, bool allowGlide, const VoiceSettings& s) noexcept
{
    const float volts = dsp::noteToVolts(newNote);
    glide.setType(s.glideType);
    glide.setTime(glideSeconds);
    if (note < 0 || !allowGlide)
        glide.jumpTo(volts);
    else
        glide.glideTo(volts);
    note = newNote;
}

void Voice::startNote(int newNote, bool legato, float gapSeconds, float glideSeconds, bool legatoGlide,
                      const VoiceSettings& s) noexcept
{
    glideTo(newNote, glideSeconds, !legatoGlide || legato, s);
    newVariance(s);
    if (gate && gapSeconds > 0.0f)
    {
        // Multi Trig : le gate retombe brièvement, puis l'enveloppe repart.
        gapSamples = static_cast<int>(gapSeconds * sr);
        env.gateOff();
        kbEnv.gateOff();
    }
    else
    {
        gapSamples = 0;
        env.gateOn();
        kbEnv.gateOn();
    }
    gate = true;
    ladder.kick();
}

void Voice::changeNote(int newNote, float glideSeconds, const VoiceSettings& s) noexcept
{
    glideTo(newNote, glideSeconds, true, s);
    newVariance(s);
}

void Voice::release() noexcept
{
    gate = false;
    gapSamples = 0;
    env.gateOff();
    kbEnv.gateOff();
}

bool Voice::isSounding(VcaMode mode) const noexcept
{
    if (gate)
        return true;
    switch (mode)
    {
    case VcaMode::env:
        return !env.isIdle();
    case VcaMode::kbRelease:
        return !kbEnv.isIdle() || !env.isIdle();
    case VcaMode::drone:
        return true;
    }
    return false;
}

float Voice::processSample(const VoiceFrame& f, const VoiceSettings& s) noexcept
{
    if (gapSamples > 0 && --gapSamples == 0)
    {
        env.gateOn();
        kbEnv.gateOn();
    }

    // Hauteurs (1 V/oct).
    const float kb = glide.processSample(!s.gatedGlide || gate);
    const float d1 = s.drift ? drift1.processSample() * cal::driftCents / 1200.0f : 0.0f;
    const float d2 = s.drift ? drift2.processSample() * cal::driftCents / 1200.0f : 0.0f;
    const float common =
        kb + (f.fineSemitones + varianceSemitones) / 12.0f + f.bendOctaves + f.lfoPitchOctaves;
    const float v1 = common + f.osc1Octave + d1;
    const float v2 = common + f.osc2Octave + f.osc2Semitones / 12.0f + d2;

    lastOsc1Volts = v1;
    const double f1 = dsp::voltsToHz(v1);
    // LIN FM (H5) : linéaire, la fréquence ne passe pas sous 0.
    const double f2 = std::max(0.0, static_cast<double>(dsp::voltsToHz(v2)) *
                                        (1.0 + static_cast<double>(cal::linFmIndexPerVolt * f.linFmVolts)));

    // PWM (carré et impulsion seulement) : +5 V resserre l'impulsion jusqu'à la butée de 5 %.
    const auto width = [&f](const dsp::Vco& o) noexcept
    {
        const float base = o.baseWidth() + f.lfoPulseWidth;
        return base - std::clamp(f.pwmVolts / 5.0f, 0.0f, 1.0f) * (base - cal::minPulseWidth);
    };
    osc1.setWave(f.osc1Wave);
    osc2.setWave(f.osc2Wave);
    const float o1 = osc1.processSample(f1 / sr, width(osc1));
    const float o2 = osc2.processSample(f2 / sr, width(osc2), f.sync ? osc1.wrapTime() : -1.0);
    const float n = noise.bipolar() * cal::noiseLevelVolts;

    const float mixed = dsp::Mixer::processSample(o1 * 5.0f, o2 * 5.0f, n, f.mixOsc1, f.mixOsc2, f.mixNoise);

    const float e = env.processSample();
    const float kbr = kbEnv.processSample();
    ladder.setResonance(f.resonance);
    lastCutoffVolts =
        f.cutoffVolts + f.kbdTrack * kb + f.envAmtOctaves * e + f.lfoCutoffVolts + f.cutoffInVolts;
    ladder.setCutoffVolts(lastCutoffVolts);
    const float filtered = ladder.processSample(mixed);

    float vca = e;
    if (f.vcaMode == VcaMode::kbRelease)
        vca = kbr;
    else if (f.vcaMode == VcaMode::drone)
        vca = 1.0f;
    return filtered * vca;
}
} // namespace gmz
