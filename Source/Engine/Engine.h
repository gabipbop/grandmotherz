#pragma once

#include "DSP/Lfo.h"
#include "Engine/Voice.h"
#include "Voices/VoiceAllocator.h"

#include <algorithm>
#include <array>

// Moteur de synthèse (sans JUCE) : reçoit les notes, répartit les voix (VoiceAllocator), fait sonner
// chaque voix et la chaîne de sortie commune. Tourne à la fréquence suréchantillonnée ; le plugin
// s'occupe du suréchantillonnage (×4) et de la décimation.
namespace gmz
{
// Valeurs des paramètres automatisables (§14), en unités du panneau.
struct EngineParams
{
    float glide = 0.0f; // knob 0..1
    bool legatoGlide = false;
    int osc1Octave = 1;    // 0..3 = 32′ 16′ 8′ 4′
    int osc1Wave = 1;      // 0..3 = tri saw sqr pulse
    int osc2Octave = 1;    // 0..3 = 16′ 8′ 4′ 2′
    float osc2Freq = 0.0f; // −1..+1
    int osc2Wave = 2;
    bool sync = false;
    float fineTune = 0.0f; // −1..+1
    float mixOsc1 = 0.5f, mixOsc2 = 0.5f, mixNoise = 0.0f;
    float cutoffHz = 1200.0f;
    float resonance = 0.2f;
    int kbdTrack = 1;                                                    // 0..2 = off 1:2 1:1
    float envAmt = 0.4f;                                                 // −1..+1
    float attack = 0.005f, decay = 0.4f, sustain = 0.6f, release = 0.3f; // secondes, 0..1
    int vcaMode = 0;                                                     // 0..2 = env kb_rls drone
    VoiceMode voiceMode = VoiceMode::mono;
    int polyVoices = 6;
    // MODULATION (§10). Les molettes ne sont pas ici : elles suivent aussi le MIDI (setPitchWheel /
    // setModWheel).
    float lfoRateHz = 4.0f;
    int lfoWave = 0;           // 0..3 = sine saw ramp square
    float lfoPitchAmt = 0.0f;  // 0..1
    float lfoCutoffAmt = 0.3f; // 0..1
    float lfoPwAmt = 0.0f;     // 0..1
    // UTILITAIRES (§11), hors chemin : seulement entendus à travers la patch bay.
    float hpfHz = 100.0f;
    float attenuator = 0.0f; // −1..+1
};

// Réglages globaux (state, menu en phase 8).
struct EngineSettings
{
    VoiceSettings voice;
    NotePriority priority = NotePriority::last;
    bool multiTrig = false;
    float osc2RangeSemitones = 7.0f;                           // 0..18
    float pitchBendSemitones = cal::pitchBendDefaultSemitones; // 0 (off)..12
    bool kbVelUnipolar = false;                                // KB VEL OUT : −5..+5 V (défaut) ou 0..+10 V
    bool kbOutUnipolar = false;                                // KB OUT : −5..+5 V (défaut) ou 0..+10 V
    bool local =
        true; // LOCAL OFF : le clavier et l'arp ne jouent plus le moteur (KB / GATE OUT et MIDI seulement)
};

class Engine
{
public:
    static constexpr int maxVoices = VoiceAllocator::maxVoices;

    void prepare(double oversampledRate) noexcept;
    void reset() noexcept;

    void setParams(const EngineParams& p) noexcept;
    void setSettings(const EngineSettings& s) noexcept;
    // Patch bay (§13) : topologie des câbles. Les tensions sont calculées à chaque échantillon de render().
    void setPatch(const PatchBay& p) noexcept;
    const PatchBay& patch() const noexcept { return bay; }

    // Sorties calculées hors du moteur, tenues jusqu'au prochain appel :
    //  ARP / SEQ (CLOCK OUT ; KB VEL OUT = enveloppe d'accent pendant la lecture du séquenceur),
    //  chaîne de sortie à la fréquence de base (REVERB OUT, EURORACK OUT : vues avec une tranche de retard).
    void setClockOutVolts(float v) noexcept { globalOut[static_cast<std::size_t>(Out::clock)] = v; }
    void setAccent(bool active, float volts) noexcept
    {
        accentActive = active;
        accentVolts = volts;
    }
    void setOutputStageVolts(float reverbOut, float eurorackOut) noexcept
    {
        globalOut[static_cast<std::size_t>(Out::reverb)] = reverbOut;
        globalOut[static_cast<std::size_t>(Out::eurorack)] = eurorackOut;
    }
    // Tension vue par une entrée globale (CLOCK IN, ON/OFF IN, RESET IN…) au dernier échantillon rendu.
    float globalInputVolts(In input, float normalled = 0.0f) const noexcept
    {
        return JackReader{bay, globalOut, globalOut}.read(input, normalled);
    }
    // Dernière tension d'une sortie par voix, dans la voix donnée (mesures, scope de l'UI).
    float voiceOutputVolts(int voiceIndex, Out o) const noexcept
    {
        return voiceOut[static_cast<std::size_t>(std::clamp(voiceIndex, 0, maxVoices - 1))]
                       [static_cast<std::size_t>(o)];
    }
    // Dernière tension d'une sortie, vue d'un point global (voix réduites).
    float outputVolts(Out o) const noexcept { return globalOut[static_cast<std::size_t>(o)]; }

    // Molettes (§3.3) : PITCH −1..+1 (retour au centre), MOD 0..1. Dernière valeur reçue (MIDI ou paramètre).
    void setPitchWheel(float v) noexcept { pitchWheel = std::clamp(v, -1.0f, 1.0f); }
    void setModWheel(float v) noexcept { modWheel = std::clamp(v, 0.0f, 1.0f); }
    float getPitchWheel() const noexcept { return pitchWheel; }
    float getModWheel() const noexcept { return modWheel; }

    void noteOn(int note, float velocity) noexcept;
    void noteOff(int note) noexcept;
    void allNotesOff() noexcept;

    // Rend numSamples échantillons (fréquence suréchantillonnée) : somme des voix à la sortie du VCA, en
    // volts (gain 1/√N en POLY). La reverb, MIX et VOLUME suivent dans OutputStage, à la fréquence de base.
    // reverbIn (facultatif) reçoit REVERB IN : la sortie du VCA, ou ce qui y est patché.
    void render(float* out, int numSamples, float* reverbIn = nullptr) noexcept;

    const VoiceAllocator& allocator() const noexcept { return alloc; }
    const Voice& voice(int i) const noexcept { return voices[static_cast<std::size_t>(i)]; }
    int soundingVoices() const noexcept;
    const dsp::Lfo& lfo() const noexcept { return modLfo; }
    float kbVelOutVolts(int voiceIndex) const noexcept; // KB VEL OUT de la voix (vélocité)

private:
    struct Seen
    {
        int note = -1;
        bool gate = false;
        uint32_t triggers = 0;
    };

    void syncVoices() noexcept;
    void updateTriggerSource() noexcept;
    bool voiceRuns(int i) const noexcept;

    double sr = 192000.0;
    EngineParams params;
    EngineSettings settings;
    VoiceAllocator alloc;
    std::array<Voice, maxVoices> voices;
    std::array<Seen, maxVoices> seen{};

    PatchBay bay;
    OutVolts globalOut{};
    std::array<OutVolts, maxVoices> voiceOut{};
    bool accentActive = false;
    float accentVolts = 0.0f;
    float pitchWheel = 0.0f, modWheel = 0.0f;
    dsp::Lfo modLfo;
    dsp::HighPass hpf;
    dsp::Smoother attSmooth;
    dsp::Smoother cutoff, resonance, mix1, mix2, mixNoise, osc2Semis, fine, envAmt;
    dsp::Smoother pitchAmt, cutoffAmt, pwAmt, bendWheel, modWheelSmooth;
    bool smoothersPrimed = false;
};
} // namespace gmz
