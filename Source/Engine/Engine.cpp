#include "Engine/Engine.h"

#include "Calibration.h"
#include "DSP/Glide.h"
#include "DSP/Pitch.h"

#include <algorithm>
#include <cmath>

namespace gmz
{
namespace
{
dsp::Wave waveFor(int index) noexcept
{
    switch (std::clamp(index, 0, 3))
    {
    case 0:
        return dsp::Wave::triangle;
    case 1:
        return dsp::Wave::saw;
    case 2:
        return dsp::Wave::square;
    default:
        return dsp::Wave::pulse;
    }
}

dsp::LfoWave lfoWaveFor(int index) noexcept
{
    switch (std::clamp(index, 0, 3))
    {
    case 0:
        return dsp::LfoWave::sine;
    case 1:
        return dsp::LfoWave::saw;
    case 2:
        return dsp::LfoWave::ramp;
    default:
        return dsp::LfoWave::square;
    }
}

// Profondeur de PITCH AMT en octaves (H15 : loi quadratique, ±2 octaves à fond).
float pitchDepthOctaves(float amt) noexcept
{
    return std::pow(std::clamp(amt, 0.0f, 1.0f), cal::lfoPitchAmtExponent) * cal::lfoPitchMaxOctaves;
}
} // namespace

void Engine::prepare(double oversampledRate) noexcept
{
    sr = oversampledRate;
    for (int i = 0; i < maxVoices; ++i)
        voices[static_cast<std::size_t>(i)].prepare(sr, static_cast<uint32_t>(i + 1));
    for (auto* s : {&cutoff, &resonance, &mix1, &mix2, &mixNoise, &osc2Semis, &fine, &envAmt, &volume})
        s->prepare(sr);
    for (auto* s : {&pitchAmt, &cutoffAmt, &pwAmt})
        s->prepare(sr);
    bendWheel.prepare(sr, cal::wheelSmoothingSeconds);
    modWheelSmooth.prepare(sr, cal::wheelSmoothingSeconds);
    modLfo.prepare(sr);
    dcBlock.prepare(sr);
    dcBlock.setCutoff(cal::outputDcBlockHz);
    smoothersPrimed = false;
    reset();
}

void Engine::reset() noexcept
{
    alloc.allNotesOff();
    for (auto& v : voices)
        v.reset();
    seen = {};
    modLfo.reset();
    dcBlock.reset();
}

void Engine::setSettings(const EngineSettings& s) noexcept
{
    settings = s;
    alloc.setPriority(s.priority);
    alloc.setMultiTrig(s.multiTrig);
}

void Engine::setParams(const EngineParams& p) noexcept
{
    params = p;
    alloc.configure(p.voiceMode, p.polyVoices);
    syncVoices(); // un changement de mode coupe toutes les notes
    for (auto& v : voices)
        v.setEnvelope(p.attack, p.decay, p.sustain, p.release);

    if (!smoothersPrimed)
    {
        smoothersPrimed = true;
        cutoff.snap(dsp::hzToVolts(p.cutoffHz));
        resonance.snap(p.resonance);
        mix1.snap(p.mixOsc1);
        mix2.snap(p.mixOsc2);
        mixNoise.snap(p.mixNoise);
        osc2Semis.snap(0.0f);
        fine.snap(p.fineTune * cal::fineTuneSemitones);
        envAmt.snap(p.envAmt * cal::envAmtOctaves);
        volume.snap(p.volume);
        pitchAmt.snap(pitchDepthOctaves(p.lfoPitchAmt));
        cutoffAmt.snap(p.lfoCutoffAmt);
        pwAmt.snap(p.lfoPwAmt);
        bendWheel.snap(pitchWheel);
        modWheelSmooth.snap(modWheel);
    }
}

void Engine::noteOn(int note, float velocity) noexcept
{
    alloc.noteOn(note, velocity);
    syncVoices();
}

void Engine::noteOff(int note) noexcept
{
    alloc.noteOff(note);
    syncVoices();
}

void Engine::allNotesOff() noexcept
{
    alloc.allNotesOff();
    syncVoices();
}

// Reporte sur les voix ce que l'allocateur vient de décider.
void Engine::syncVoices() noexcept
{
    bool anyHeld = false;
    for (const auto& s : seen)
        anyHeld = anyHeld || s.gate;

    const float glideSeconds = dsp::Glide::secondsForKnob(params.glide);
    const float gap = settings.voice.multiTrigSlow ? cal::multiTrigSlowSeconds : cal::multiTrigFastSeconds;
    for (int i = 0; i < maxVoices; ++i)
    {
        const auto& st = alloc.voice(i);
        auto& v = voices[static_cast<std::size_t>(i)];
        auto& s = seen[static_cast<std::size_t>(i)];
        if (st.gate && (st.triggerCount != s.triggers || st.note != s.note))
            v.setVelocity(st.velocity);
        if (st.triggerCount != s.triggers && st.gate)
            v.startNote(st.note, anyHeld, settings.multiTrig && s.gate ? gap : 0.0f, glideSeconds,
                        params.legatoGlide, settings.voice);
        else if (st.gate && st.note != s.note)
            v.changeNote(st.note, glideSeconds, settings.voice);
        if (!st.gate && s.gate)
            v.release();
        s = {st.note, st.gate, st.triggerCount};
    }
}

bool Engine::voiceRuns(int i) const noexcept
{
    const auto& v = voices[static_cast<std::size_t>(i)];
    const auto mode = static_cast<VcaMode>(std::clamp(params.vcaMode, 0, 2));
    if (v.getNote() < 0) // jamais jouée : seule la voix MONO sonne en DRONE (sur le do central)
        return mode == VcaMode::drone && i == 0 && params.voiceMode == VoiceMode::mono;
    if (mode == VcaMode::drone && params.voiceMode == VoiceMode::mono && i != 0)
        return false;
    return v.isSounding(mode);
}

float Engine::kbVelOutVolts(int voiceIndex) const noexcept
{
    const float v = voices[static_cast<std::size_t>(std::clamp(voiceIndex, 0, maxVoices - 1))].getVelocity();
    return settings.kbVelUnipolar ? v * cal::kbVelRangeVolts : (v - 0.5f) * cal::kbVelRangeVolts;
}

int Engine::soundingVoices() const noexcept
{
    int n = 0;
    for (int i = 0; i < maxVoices; ++i)
        n += voiceRuns(i) ? 1 : 0;
    return n;
}

void Engine::render(float* out, int numSamples) noexcept
{
    const bool poly = params.voiceMode == VoiceMode::poly;
    const float sumGain = poly ? 1.0f / std::sqrt(static_cast<float>(std::max(1, params.polyVoices))) : 1.0f;

    std::array<bool, maxVoices> runs{};
    for (int i = 0; i < maxVoices; ++i)
        runs[static_cast<std::size_t>(i)] = voiceRuns(i);

    VoiceFrame f;
    f.osc1Octave = static_cast<float>(std::clamp(params.osc1Octave, 0, 3) - 2);
    f.osc2Octave = static_cast<float>(std::clamp(params.osc2Octave, 0, 3) - 1);
    f.osc1Wave = waveFor(params.osc1Wave);
    f.osc2Wave = waveFor(params.osc2Wave);
    f.sync = params.sync;
    f.kbdTrack = 0.5f * static_cast<float>(std::clamp(params.kbdTrack, 0, 2));
    f.vcaMode = static_cast<VcaMode>(std::clamp(params.vcaMode, 0, 2));

    // FREQUENCY d'OSC 2 : ±plage autour de l'unisson, ou 0 → +24 demi-tons en SYNC (H4).
    const float semisTarget = params.sync ? 0.5f * (params.osc2Freq + 1.0f) * cal::osc2SyncRangeSemitones
                                          : params.osc2Freq * settings.osc2RangeSemitones;
    const float cutoffTarget =
        dsp::hzToVolts(std::clamp(params.cutoffHz, cal::cutoffMinHz, cal::cutoffMaxHz));

    // MODULATION : un seul LFO, commun à toutes les voix (aussi en POLY).
    modLfo.setWave(lfoWaveFor(params.lfoWave));
    const double lfoHz = std::clamp(params.lfoRateHz, cal::lfoRateMinHz, cal::lfoRateMaxHz);
    const float pitchTarget = pitchDepthOctaves(params.lfoPitchAmt);
    const float bendRange = std::clamp(settings.pitchBendSemitones, 0.0f, 12.0f) / 12.0f;

    for (int n = 0; n < numSamples; ++n)
    {
        f.cutoffVolts = cutoff.process(cutoffTarget);
        f.resonance = resonance.process(params.resonance);
        f.mixOsc1 = mix1.process(params.mixOsc1);
        f.mixOsc2 = mix2.process(params.mixOsc2);
        f.mixNoise = mixNoise.process(params.mixNoise);
        f.osc2Semitones = osc2Semis.process(semisTarget);
        f.fineSemitones = fine.process(params.fineTune * cal::fineTuneSemitones);
        f.envAmtOctaves = envAmt.process(params.envAmt * cal::envAmtOctaves);
        const float vol = volume.process(params.volume);

        const float lfo = modLfo.processSample(lfoHz) / cal::lfoPeakVolts; // ±1
        const float wheel = modWheelSmooth.process(modWheel);
        f.lfoPitchOctaves = lfo * wheel * pitchAmt.process(pitchTarget);
        f.lfoCutoffVolts = lfo * wheel * cutoffAmt.process(params.lfoCutoffAmt) * cal::lfoCutoffMaxOctaves;
        f.lfoPulseWidth = lfo * wheel * pwAmt.process(params.lfoPwAmt) * cal::lfoPwMaxSwing;
        f.bendOctaves = bendWheel.process(pitchWheel) * bendRange;
        switch (cables.cutoffIn)
        {
        case CvSource::none:
            f.cutoffInVolts = 0.0f;
            break;
        case CvSource::lfoWave:
            f.cutoffInVolts = modLfo.value();
            break;
        case CvSource::sampleHold:
            f.cutoffInVolts = modLfo.sampleHold();
            break;
        }

        float sum = 0.0f;
        for (int i = 0; i < maxVoices; ++i)
            if (runs[static_cast<std::size_t>(i)])
                sum += voices[static_cast<std::size_t>(i)].processSample(f, settings.voice);

        // Chaîne de sortie : DC-block, volume, ±5 V → ±1, écrêtage doux de sécurité.
        const float y = dcBlock.highpass(sum * sumGain) * vol / cal::outputVolts;
        out[n] = dsp::softClip(y, cal::outputClipKnee);
    }

    for (int i = 0; i < maxVoices; ++i)
        alloc.markSilent(i, !voiceRuns(i));
}
} // namespace gmz
