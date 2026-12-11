#pragma once

#include "Engine/Engine.h"
#include "Engine/OutputStage.h"
#include "Patch/PatchBay.h"
#include "Presets/PresetManager.h"
#include "Sequencer/ArpSeq.h"
#include "Settings.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

class GrandmotherzProcessor final : public juce::AudioProcessor, public gmz::PresetTarget
{
public:
    GrandmotherzProcessor();
    ~GrandmotherzProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; } // reverb à ressort

    // Programmes de l'hôte = presets d'usine (le 0 est « Init », le son par défaut).
    int getNumPrograms() override { return presets.numFactory(); }
    int getCurrentProgram() override { return std::max(0, presets.currentFactory()); }
    void setCurrentProgram(int index) override { presets.loadFactory(index); }
    const juce::String getProgramName(int index) override { return presets.factoryName(index); }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    const gmz::VoiceAllocator& getVoices() const noexcept { return engine.allocator(); }
    const gmz::Engine& getEngine() const noexcept { return engine; }
    const gmz::ArpSeq& getArpSeq() const noexcept { return arpSeq; }

    // Suréchantillonnage en cours (réglage global ×2, ×4 ou ×8).
    int getOversamplingFactor() const noexcept { return osFactor; }

    // Interface : ce que le panneau affiche, écrit par le thread audio (molettes suivies en MIDI, LEDs).
    float shownPitchWheel() const noexcept { return uiPitchWheel.load(std::memory_order_relaxed); }
    float shownModWheel() const noexcept { return uiModWheel.load(std::memory_order_relaxed); }
    bool arpLedOn() const noexcept { return uiArpLed.load(std::memory_order_relaxed); }
    bool lfoLedOn() const noexcept { return uiLfoLed.load(std::memory_order_relaxed); }

    // Réglages globaux (§14). Message thread ; passés au thread audio au début du bloc suivant. Changer le
    // suréchantillonnage relance prepareToPlay (traitement suspendu le temps de l'échange).
    void setGlobalSettings(const gmz::GlobalSettings& s);
    gmz::GlobalSettings getGlobalSettings() const;

    // Presets (son seulement : paramètres, câbles, séquences).
    gmz::PresetManager& getPresets() noexcept { return presets; }
    juce::ValueTree capturePreset() override;
    void applyPreset(const juce::ValueTree& preset) override;

    // Patch bay (§13). Appels depuis le message thread (UI, state, rendus) : chaque changement envoie une
    // copie de la topologie au thread audio par une FIFO, appliquée au début du bloc suivant.
    bool connect(gmz::Jack from, gmz::Jack to);
    void disconnect(gmz::Jack from, gmz::Jack to);
    void unplug(gmz::In input);
    void clearPatch();
    void setPatch(const gmz::PatchBay& p);
    gmz::PatchBay getPatch() const;
    // Raccourci : réglages globaux de l'ARP / SEQ seulement (rendus, tests).
    void setArpSettings(const gmz::ArpSeqSettings& s)
    {
        auto g = getGlobalSettings();
        g.arp = s;
        setGlobalSettings(g);
    }

private:
    void handleMidi(const juce::MidiMessage& m, int at) noexcept;
    void applySettings(const gmz::GlobalSettings& s) noexcept;
    void syncSettingsIn() noexcept;
    void sendMidi(const juce::MidiMessage& m, int at) noexcept;
    void sendClock(int chunkStart, int len) noexcept;
    gmz::EngineParams readParams() const noexcept;

    // Pointeurs vers les valeurs brutes, résolus une fois (aucune recherche par nom sur le thread audio).
    struct Raw
    {
        std::atomic<float>*glide, *legatoGlide, *osc1Octave, *osc1Wave, *osc2Octave, *osc2Freq, *osc2Wave,
            *sync, *fineTune, *mixOsc1, *mixOsc2, *mixNoise, *cutoff, *resonance, *kbdTrack, *envAmt, *attack,
            *decay, *sustain, *release, *vcaMode, *volume, *voiceMode, *polyVoices, *lfoRate, *lfoWave,
            *lfoPitchAmt, *lfoCutoffAmt, *lfoPwAmt, *pitchWheel, *modWheel, *reverbMix, *reverbShock,
            *arpRate, *arpTriplet, *arpMode, *arpDirection, *arpOctSeq, *arpPlay, *arpHold, *arpTap, *arpTie,
            *arpRest, *arpAccent, *hpfCutoff, *attenuator;
    };

    void readWheels() noexcept;
    void readArp() noexcept;
    void syncSequencesOut() noexcept;
    void syncSequencesIn() noexcept;
    void loadSequences(const std::array<gmz::Sequence, gmz::ArpSeq::numSequences>& seqs); // message thread
    void renderTo(int at) noexcept; // fait sonner le moteur jusqu'à `at` (fréquence de base) dans la tranche
    void publishPatch();            // message thread, sous patchLock
    void drainPatch() noexcept;

    // Les notes de l'ARP / SEQ arrivent ici, à l'échantillon près.
    struct ArpBridge final : gmz::ArpSink
    {
        GrandmotherzProcessor* owner = nullptr;
        int base = 0;
        void arpEvent(const gmz::ArpEvent& e, int offset) noexcept override;
    };

    // Réglages globaux partagés avec le message thread (try-lock côté audio, comme les séquences).
    juce::SpinLock settingsLock;
    gmz::GlobalSettings sharedSettings;
    std::atomic<bool> settingsToLoad{false};
    gmz::MidiSettings midiSettings; // copie du thread audio
    int osFactor = gmz::GlobalSettings{}.oversampling;
    std::atomic<float> uiPitchWheel{0.0f}, uiModWheel{0.0f};
    std::atomic<bool> uiArpLed{false}, uiLfoLed{false};
    double preparedRate = 0.0; // fréquence de base reçue par prepareToPlay (0 : pas encore préparé)
    int preparedBlock = 0;

    // MIDI OUT : construit pendant le bloc, puis échangé avec le buffer de l'hôte.
    juce::MidiBuffer midiIn, midiOut;
    int chunkStart = 0;
    bool clockWasRunning = false;
    long long nextClockTick = 0; // prochaine impulsion d'horloge MIDI (24 par noire)

    gmz::PresetManager presets{*this};

    juce::AudioProcessorValueTreeState state;
    Raw raw{};
    gmz::Engine engine;
    gmz::OutputStage output;
    bool shockWasOn = false;
    gmz::ArpSeq arpSeq;
    ArpBridge bridge;
    bool tapWasOn = false, tieWasOn = false, restWasOn = false, accentWasOn = false;
    float* renderBuffer = nullptr;   // tranche suréchantillonnée en cours : sortie du VCA
    float* renderReverbIn = nullptr; // et REVERB IN
    int renderPos = 0;

    // Patch bay : copie de référence côté message thread (state, UI), FIFO de copies vers le thread audio.
    mutable juce::CriticalSection patchLock;
    gmz::PatchBay patchMirror;
    static constexpr int patchQueueSize = 32;
    juce::AbstractFifo patchFifo{patchQueueSize};
    std::array<gmz::PatchBay, patchQueueSize> patchQueue{};

    // Séquences partagées avec le message thread (state) : le thread audio ne fait que des try-lock.
    juce::SpinLock sequenceLock;
    std::array<gmz::Sequence, gmz::ArpSeq::numSequences> sharedSequences{};
    uint32_t publishedRevision = 0;
    std::atomic<bool> sequencesToLoad{false};
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::AudioBuffer<float> chunkBuffer; // 2 canaux : sortie du VCA, REVERB IN
    // Tranche de rendu (fréquence de base) : MIDI, ARP / SEQ et sorties REVERB / EURORACK vues par les
    // entrées du moteur avec au plus une tranche de retard.
    static constexpr int chunkSize = 16;
    // Molettes : la dernière source qui bouge gagne (paramètre automatisé ou MIDI).
    float lastPitchParam = 0.0f, lastModParam = 0.0f;
    int modMsb = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrandmotherzProcessor)
};
