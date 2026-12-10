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
};

// Sources de CV pour les entrées de patch déjà gérées par le moteur. Aperçu de la patch bay (phase 7) :
// seule CUTOFF IN existe pour l'instant, utilisée par les rendus d'écoute (S/H → CUTOFF IN).
enum class CvSource
{
    none,
    lfoWave,
    sampleHold,
    kbVelOut // KB VEL OUT : vélocité du clavier, ou enveloppe d'accent en lecture du séquenceur
};

struct Cables
{
    CvSource cutoffIn = CvSource::none;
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
};

class Engine
{
public:
    static constexpr int maxVoices = VoiceAllocator::maxVoices;

    void prepare(double oversampledRate) noexcept;
    void reset() noexcept;

    void setParams(const EngineParams& p) noexcept;
    void setSettings(const EngineSettings& s) noexcept;
    void setCables(const Cables& c) noexcept { cables = c; }
    const Cables& getCables() const noexcept { return cables; }
    // KB VEL OUT tel que calculé hors du moteur (accent de l'ARP / SEQ), pour les câbles qui le lisent.
    void setKbVelOutVolts(float v) noexcept { kbVelOut = v; }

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
    void render(float* out, int numSamples) noexcept;

    const VoiceAllocator& allocator() const noexcept { return alloc; }
    const Voice& voice(int i) const noexcept { return voices[static_cast<std::size_t>(i)]; }
    int soundingVoices() const noexcept;
    const dsp::Lfo& lfo() const noexcept { return modLfo; }
    float kbVelOutVolts(int voiceIndex) const noexcept; // KB VEL OUT de la voix (non câblée en interne)

private:
    struct Seen
    {
        int note = -1;
        bool gate = false;
        uint32_t triggers = 0;
    };

    void syncVoices() noexcept;
    bool voiceRuns(int i) const noexcept;

    double sr = 192000.0;
    EngineParams params;
    EngineSettings settings;
    VoiceAllocator alloc;
    std::array<Voice, maxVoices> voices;
    std::array<Seen, maxVoices> seen{};

    Cables cables;
    float pitchWheel = 0.0f, modWheel = 0.0f;
    float kbVelOut = 0.0f;
    dsp::Lfo modLfo;
    dsp::Smoother cutoff, resonance, mix1, mix2, mixNoise, osc2Semis, fine, envAmt;
    dsp::Smoother pitchAmt, cutoffAmt, pwAmt, bendWheel, modWheelSmooth;
    bool smoothersPrimed = false;
};
} // namespace gmz
