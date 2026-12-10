#pragma once

#include "Calibration.h"
#include "DSP/Adsr.h"
#include "DSP/Lfo.h"

#include <cmath>
#include <juce_audio_processors/juce_audio_processors.h>

// IDs APVTS en snake_case, jamais renommés après la v1 (§14 de la spec).
// Les modules arrivent phase par phase : phase 3 = voix (glide, VCO, mixeur, filtre, ADSR, VCA, utilitaires).
namespace gmz::params
{
inline constexpr const char* glide = "glide";
inline constexpr const char* legatoGlide = "legato_glide";
inline constexpr const char* osc1Octave = "osc1_octave";
inline constexpr const char* osc1Wave = "osc1_wave";
inline constexpr const char* osc2Octave = "osc2_octave";
inline constexpr const char* osc2Freq = "osc2_freq";
inline constexpr const char* osc2Wave = "osc2_wave";
inline constexpr const char* oscSync = "osc_sync";
inline constexpr const char* fineTune = "fine_tune";
inline constexpr const char* mixOsc1 = "mix_osc1";
inline constexpr const char* mixOsc2 = "mix_osc2";
inline constexpr const char* mixNoise = "mix_noise";
inline constexpr const char* cutoff = "cutoff";
inline constexpr const char* resonance = "resonance";
inline constexpr const char* kbdTrack = "kbd_track";
inline constexpr const char* envAmt = "env_amt";
inline constexpr const char* attack = "attack";
inline constexpr const char* decay = "decay";
inline constexpr const char* sustain = "sustain";
inline constexpr const char* release = "release";
inline constexpr const char* vcaMode = "vca_mode";
inline constexpr const char* hpfCutoff = "hpf_cutoff";
inline constexpr const char* attenuator = "attenuator";
inline constexpr const char* volume = "volume";
inline constexpr const char* voiceMode = "voice_mode";
inline constexpr const char* polyVoices = "poly_voices";
inline constexpr const char* lfoRate = "lfo_rate";
inline constexpr const char* lfoWave = "lfo_wave";
inline constexpr const char* lfoPitchAmt = "lfo_pitch_amt";
inline constexpr const char* lfoCutoffAmt = "lfo_cutoff_amt";
inline constexpr const char* lfoPwAmt = "lfo_pw_amt";
inline constexpr const char* pitchWheel = "pitch_wheel";
inline constexpr const char* modWheel = "mod_wheel";
inline constexpr const char* reverbMix = "reverb_mix";
inline constexpr const char* reverbShock = "reverb_shock";
inline constexpr const char* arpRate = "arp_rate";
inline constexpr const char* arpTriplet = "arp_triplet";
inline constexpr const char* arpMode = "arp_mode";
inline constexpr const char* arpDirection = "arp_direction";
inline constexpr const char* arpOctSeq = "arp_oct_seq";
inline constexpr const char* arpPlay = "arp_play";
inline constexpr const char* arpHold = "arp_hold";
inline constexpr const char* arpTap = "arp_tap";
inline constexpr const char* arpTie = "arp_tie";
inline constexpr const char* arpRest = "arp_rest";
inline constexpr const char* arpAccent = "arp_accent";

// Boutons à appui (un passage à « on » = un appui) : jamais sauvés dans un preset.
inline bool isMomentary(const juce::String& id)
{
    return id == arpTap || id == arpTie || id == arpRest || id == arpAccent || id == reverbShock;
}

// Plage exponentielle (knob ↔ Hz) : la course de l'automation suit celle du knob du panneau.
inline juce::NormalisableRange<float> expRange(float lo, float hi)
{
    return {lo, hi, [](float a, float b, float x) { return a * std::pow(b / a, x); },
            [](float a, float b, float v) { return std::log(v / a) / std::log(b / a); }};
}

// Temps d'enveloppe en secondes, avec la loi mesurée des knobs (H6).
inline juce::NormalisableRange<float> envelopeRange()
{
    return {cal::envLawSeconds[0], cal::envLawSeconds[3],
            [](float, float, float x) { return dsp::Adsr::secondsForKnob(x); },
            [](float, float, float v) { return dsp::Adsr::knobForSeconds(v); }};
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using Float = AudioParameterFloat;
    using Choice = AudioParameterChoice;
    using Bool = AudioParameterBool;
    const NormalisableRange<float> unit{0.0f, 1.0f};
    const NormalisableRange<float> bipolar{-1.0f, 1.0f};
    const StringArray waves{"TRI", "SAW", "SQR", "PULSE"};

    const auto seconds = AudioParameterFloatAttributes().withStringFromValueFunction(
        [](float v, int)
        { return v < 1.0f ? String(roundToInt(v * 1000.0f)) + " ms" : String(v, 2) + " s"; });
    const auto hertz = AudioParameterFloatAttributes().withStringFromValueFunction(
        [](float v, int)
        { return v < 1000.0f ? String(roundToInt(v)) + " Hz" : String(v / 1000.0f, 2) + " kHz"; });

    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto add = [&layout](auto p) { layout.add(std::move(p)); };

    add(std::make_unique<Float>(ParameterID{glide, 1}, "Glide", unit, 0.0f));
    add(std::make_unique<Bool>(ParameterID{legatoGlide, 1}, "Legato Glide", false));
    add(std::make_unique<Choice>(ParameterID{osc1Octave, 1}, "Osc 1 Octave",
                                 StringArray{"32'", "16'", "8'", "4'"}, 1));
    add(std::make_unique<Choice>(ParameterID{osc1Wave, 1}, "Osc 1 Wave", waves, 1));
    add(std::make_unique<Choice>(ParameterID{osc2Octave, 1}, "Osc 2 Octave",
                                 StringArray{"16'", "8'", "4'", "2'"}, 1));
    add(std::make_unique<Float>(ParameterID{osc2Freq, 1}, "Osc 2 Frequency", bipolar, 0.0f));
    add(std::make_unique<Choice>(ParameterID{osc2Wave, 1}, "Osc 2 Wave", waves, 2));
    add(std::make_unique<Bool>(ParameterID{oscSync, 1}, "Sync", false));
    add(std::make_unique<Float>(ParameterID{fineTune, 1}, "Fine Tune", bipolar, 0.0f));
    add(std::make_unique<Float>(ParameterID{mixOsc1, 1}, "Mixer Osc 1", unit, 0.5f));
    add(std::make_unique<Float>(ParameterID{mixOsc2, 1}, "Mixer Osc 2", unit, 0.5f));
    add(std::make_unique<Float>(ParameterID{mixNoise, 1}, "Mixer Noise", unit, 0.0f));
    add(std::make_unique<Float>(ParameterID{cutoff, 1}, "Cutoff",
                                expRange(cal::cutoffMinHz, cal::cutoffMaxHz), 1200.0f, hertz));
    add(std::make_unique<Float>(ParameterID{resonance, 1}, "Resonance", unit, 0.2f));
    add(std::make_unique<Choice>(ParameterID{kbdTrack, 1}, "Kbd Track", StringArray{"OFF", "1:2", "1:1"}, 1));
    add(std::make_unique<Float>(ParameterID{envAmt, 1}, "Envelope Amt", bipolar, 0.4f));
    add(std::make_unique<Float>(ParameterID{attack, 1}, "Attack", envelopeRange(), 0.005f, seconds));
    add(std::make_unique<Float>(ParameterID{decay, 1}, "Decay", envelopeRange(), 0.4f, seconds));
    add(std::make_unique<Float>(ParameterID{sustain, 1}, "Sustain", unit, 0.6f));
    add(std::make_unique<Float>(ParameterID{release, 1}, "Release", envelopeRange(), 0.3f, seconds));
    add(std::make_unique<Choice>(ParameterID{vcaMode, 1}, "VCA Mode", StringArray{"ENV", "KB RLS", "DRONE"},
                                 0));
    add(std::make_unique<Float>(ParameterID{hpfCutoff, 1}, "High Pass",
                                expRange(cal::hpfMinHz, cal::hpfMaxHz), 100.0f, hertz));
    add(std::make_unique<Float>(ParameterID{attenuator, 1}, "Attenuator", bipolar, 0.0f));
    add(std::make_unique<Float>(ParameterID{volume, 1}, "Volume", unit, 0.7f));
    add(std::make_unique<Choice>(ParameterID{voiceMode, 1}, "Voice Mode", StringArray{"MONO", "POLY"}, 0));
    add(std::make_unique<AudioParameterInt>(ParameterID{polyVoices, 1}, "Poly Voices", 2, 8, 6));

    // MODULATION (§10) et molettes (§3.3).
    const auto lfoHertz = AudioParameterFloatAttributes().withStringFromValueFunction(
        [](float v, int)
        {
            return v < 10.0f     ? String(v, 2) + " Hz"
                   : v < 1000.0f ? String(v, 1) + " Hz"
                                 : String(v / 1000.0f, 2) + " kHz";
        });
    add(std::make_unique<Float>(ParameterID{lfoRate, 1}, "LFO Rate",
                                expRange(cal::lfoRateMinHz, cal::lfoRateMaxHz), 4.0f, lfoHertz));
    add(std::make_unique<Choice>(ParameterID{lfoWave, 1}, "LFO Waveform",
                                 StringArray{"SINE", "SAW", "RAMP", "SQUARE"}, 0));
    add(std::make_unique<Float>(ParameterID{lfoPitchAmt, 1}, "Pitch Amt", unit, 0.0f));
    add(std::make_unique<Float>(ParameterID{lfoCutoffAmt, 1}, "Cutoff Amt", unit, 0.3f));
    add(std::make_unique<Float>(ParameterID{lfoPwAmt, 1}, "Pulse Width Amt", unit, 0.0f));
    add(std::make_unique<Float>(ParameterID{pitchWheel, 1}, "Pitch Wheel", bipolar, 0.0f));
    add(std::make_unique<Float>(ParameterID{modWheel, 1}, "Mod Wheel", unit, 0.0f));

    // Reverb à ressort (§8, §9) : MIX, et le choc (bouton : chaque passage à « on » fait claquer la cuve).
    add(std::make_unique<Float>(ParameterID{reverbMix, 1}, "Reverb Mix", unit, 0.15f));
    add(std::make_unique<Bool>(ParameterID{reverbShock, 1}, "Reverb Shock", false));

    // ARP / SEQ (§12). RATE : 20–280 pas/min en interne, division du tempo quand l'horloge est externe.
    add(std::make_unique<Float>(ParameterID{arpRate, 1}, "Arp Rate", unit, (120.0f - 20.0f) / 260.0f));
    add(std::make_unique<Bool>(ParameterID{arpTriplet, 1}, "Arp Triplet", false));
    add(std::make_unique<Choice>(ParameterID{arpMode, 1}, "Arp Mode", StringArray{"ARP", "SEQ", "REC"}, 0));
    add(std::make_unique<Choice>(ParameterID{arpDirection, 1}, "Arp Direction",
                                 StringArray{"ORDR", "FWD/BKWD", "RNDM"}, 0));
    add(std::make_unique<Choice>(ParameterID{arpOctSeq, 1}, "Arp Oct / Seq", StringArray{"1", "2", "3"}, 0));
    add(std::make_unique<Bool>(ParameterID{arpPlay, 1}, "Arp Play", false));
    add(std::make_unique<Bool>(ParameterID{arpHold, 1}, "Arp Hold", false));
    // Boutons (chaque passage à « on » compte comme un appui).
    add(std::make_unique<Bool>(ParameterID{arpTap, 1}, "Arp Tap", false));
    add(std::make_unique<Bool>(ParameterID{arpTie, 1}, "Seq Tie", false));
    add(std::make_unique<Bool>(ParameterID{arpRest, 1}, "Seq Rest", false));
    add(std::make_unique<Bool>(ParameterID{arpAccent, 1}, "Seq Accent", false));
    return layout;
}
} // namespace gmz::params
