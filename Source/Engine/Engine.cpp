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
    for (auto* s : {&cutoff, &resonance, &mix1, &mix2, &mixNoise, &osc2Semis, &fine, &envAmt})
        s->prepare(sr);
    for (auto* s : {&pitchAmt, &cutoffAmt, &pwAmt})
        s->prepare(sr);
    bendWheel.prepare(sr, cal::wheelSmoothingSeconds);
    modWheelSmooth.prepare(sr, cal::wheelSmoothingSeconds);
    modLfo.prepare(sr);
    hpf.prepare(sr);
    attSmooth.prepare(sr);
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
    hpf.reset();
    globalOut = {};
    voiceOut = {};
}

void Engine::setPatch(const PatchBay& p) noexcept
{
    bay = p;
    updateTriggerSource();
}

// L'ADSR suit TRIGGER IN quand il est patché, ou quand LOCAL est éteint (le GATE n'y arrive plus).
void Engine::updateTriggerSource() noexcept
{
    const bool external = bay.isPatched(In::trigger) || !settings.local;
    for (auto& v : voices)
        v.setExternalTrigger(external);
}

void Engine::setSettings(const EngineSettings& s) noexcept
{
    settings = s;
    alloc.setPriority(s.priority);
    alloc.setMultiTrig(s.multiTrig);
    updateTriggerSource();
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
        pitchAmt.snap(pitchDepthOctaves(p.lfoPitchAmt));
        cutoffAmt.snap(p.lfoCutoffAmt);
        pwAmt.snap(p.lfoPwAmt);
        bendWheel.snap(pitchWheel);
        modWheelSmooth.snap(modWheel);
        attSmooth.snap(p.attenuator);
    }
    hpf.setCutoff(std::clamp(p.hpfHz, cal::hpfMinHz, cal::hpfMaxHz));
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

void Engine::render(float* out, int numSamples, float* reverbIn) noexcept
{
    const bool poly = params.voiceMode == VoiceMode::poly;
    const float sumGain = poly ? 1.0f / std::sqrt(static_cast<float>(std::max(1, params.polyVoices))) : 1.0f;
    const bool patched = !bay.empty();

    // Voix qui tournent. Avec des câbles, une voix déjà jouée continue de tourner même muette (ses sorties
    // peuvent servir ailleurs, TRIGGER IN ou VCA AMT IN peuvent la rouvrir) ; en MONO, la voix tourne
    // toujours, comme le hardware.
    std::array<bool, maxVoices> runs{};
    for (int i = 0; i < maxVoices; ++i)
    {
        bool r = voiceRuns(i);
        if (patched && !r)
            r = poly ? voices[static_cast<std::size_t>(i)].getNote() >= 0 && i < params.polyVoices : i == 0;
        runs[static_cast<std::size_t>(i)] = r;
    }
    const int lastVoice = std::clamp(alloc.lastTriggeredVoice(), 0, maxVoices - 1);
    for (int i = 0; i < maxVoices; ++i)
        voiceOut[static_cast<std::size_t>(i)][static_cast<std::size_t>(Out::kbVel)] =
            accentActive ? accentVolts : kbVelOutVolts(i);

    VoiceFrame f;
    f.osc1Octave = static_cast<float>(std::clamp(params.osc1Octave, 0, 3) - 2);
    f.osc2Octave = static_cast<float>(std::clamp(params.osc2Octave, 0, 3) - 1);
    f.osc1Wave = waveFor(params.osc1Wave);
    f.osc2Wave = waveFor(params.osc2Wave);
    f.sync = params.sync;
    f.kbdTrack = 0.5f * static_cast<float>(std::clamp(params.kbdTrack, 0, 2));
    f.vcaMode = static_cast<VcaMode>(std::clamp(params.vcaMode, 0, 2));
    f.kbOutOffsetVolts = settings.kbOutUnipolar ? cal::kbOutUnipolarOffsetVolts : 0.0f;
    f.local = settings.local;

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

    const JackReader globalIn{bay, globalOut, globalOut};
    const auto at = [](Out o) { return static_cast<std::size_t>(o); };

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

        // Points globaux, avant les voix : LFO (RATE IN 1 V/oct sommé, SYNC IN), ATTENUATOR, HIGH PASS.
        // Une entrée globale qui lit une sortie de voix voit l'échantillon précédent.
        const double hz =
            globalIn.patched(In::lfoRate)
                ? std::clamp(lfoHz * std::exp2(static_cast<double>(globalIn.read(In::lfoRate, 0.0f))), 0.0,
                             0.45 * sr)
                : lfoHz;
        const float lfo =
            modLfo.processSample(hz, globalIn.read(In::lfoSync, 0.0f)) / cal::lfoPeakVolts; // ±1
        globalOut[at(Out::lfoWave)] = modLfo.value();
        globalOut[at(Out::sampleHold)] = modLfo.sampleHold();
        globalOut[at(Out::att)] = dsp::Attenuator::processSample(
            attSmooth.process(params.attenuator), globalIn.read(In::att, cal::attenuatorNormalVolts));
        globalOut[at(Out::hpf)] = hpf.processSample(globalIn.read(In::hpf, 0.0f));

        const float wheel = modWheelSmooth.process(modWheel);
        f.lfoPitchOctaves = lfo * wheel * pitchAmt.process(pitchTarget);
        f.lfoCutoffVolts = lfo * wheel * cutoffAmt.process(params.lfoCutoffAmt) * cal::lfoCutoffMaxOctaves;
        f.lfoPulseWidth = lfo * wheel * pwAmt.process(params.lfoPwAmt) * cal::lfoPwMaxSwing;
        f.bendOctaves = bendWheel.process(pitchWheel) * bendRange;

        float sum = 0.0f;
        for (int i = 0; i < maxVoices; ++i)
        {
            const auto vi = static_cast<std::size_t>(i);
            if (runs[vi])
                sum += voices[vi].processSample(f, settings.voice, JackReader{bay, voiceOut[vi], globalOut},
                                                voiceOut[vi]);
        }
        const float vcaOut = sum * sumGain;

        if (patched)
        {
            // Sorties par voix vues d'un point global : somme des voix pour l'audio, dernière voix
            // déclenchée pour une CV (§3.5). En MONO, c'est la voix unique.
            for (int o = 0; o < numOutputs; ++o)
            {
                const auto jack = static_cast<Out>(o);
                if (!isPerVoice(jack))
                    continue;
                if (isAudio(jack))
                {
                    float voicesSum = 0.0f;
                    for (int i = 0; i < maxVoices; ++i)
                        if (runs[static_cast<std::size_t>(i)])
                            voicesSum += voiceOut[static_cast<std::size_t>(i)][static_cast<std::size_t>(o)];
                    globalOut[static_cast<std::size_t>(o)] = voicesSum * sumGain;
                }
                else
                {
                    globalOut[static_cast<std::size_t>(o)] =
                        voiceOut[static_cast<std::size_t>(lastVoice)][static_cast<std::size_t>(o)];
                }
            }
        }

        out[n] = vcaOut; // sortie du VCA (V), vers la chaîne de sortie (OutputStage)
        if (reverbIn != nullptr)
            reverbIn[n] = globalIn.read(In::reverb, vcaOut);
    }

    for (int i = 0; i < maxVoices; ++i)
        alloc.markSilent(i, !voiceRuns(i));
}
} // namespace gmz
