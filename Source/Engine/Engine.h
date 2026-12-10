#pragma once

#include "Engine/Voice.h"
#include "Voices/VoiceAllocator.h"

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
    float volume = 0.7f;
    VoiceMode voiceMode = VoiceMode::mono;
    int polyVoices = 6;
};

// Réglages globaux (state, menu en phase 8).
struct EngineSettings
{
    VoiceSettings voice;
    NotePriority priority = NotePriority::last;
    bool multiTrig = false;
    float osc2RangeSemitones = 7.0f; // 0..18
};

class Engine
{
public:
    static constexpr int maxVoices = VoiceAllocator::maxVoices;

    void prepare(double oversampledRate) noexcept;
    void reset() noexcept;

    void setParams(const EngineParams& p) noexcept;
    void setSettings(const EngineSettings& s) noexcept;

    void noteOn(int note, float velocity) noexcept;
    void noteOff(int note) noexcept;
    void allNotesOff() noexcept;

    // Rend numSamples échantillons (fréquence suréchantillonnée), sortie ±1.
    void render(float* out, int numSamples) noexcept;

    const VoiceAllocator& allocator() const noexcept { return alloc; }
    const Voice& voice(int i) const noexcept { return voices[static_cast<std::size_t>(i)]; }
    int soundingVoices() const noexcept;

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

    dsp::Smoother cutoff, resonance, mix1, mix2, mixNoise, osc2Semis, fine, envAmt, volume;
    dsp::OnePole dcBlock;
    bool smoothersPrimed = false;
};
} // namespace gmz
