#pragma once

#include "Engine/Engine.h"
#include "Engine/OutputStage.h"
#include "Patch/PatchBay.h"
#include "Sequencer/ArpSeq.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

class GrandmotherzProcessor final : public juce::AudioProcessor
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

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    const gmz::VoiceAllocator& getVoices() const noexcept { return engine.allocator(); }
    const gmz::Engine& getEngine() const noexcept { return engine; }
    const gmz::ArpSeq& getArpSeq() const noexcept { return arpSeq; }

    static constexpr int oversamplingFactor = 4;

    // Patch bay (§13). Appels depuis le message thread (UI, state, rendus) : chaque changement envoie une
    // copie de la topologie au thread audio par une FIFO, appliquée au début du bloc suivant.
    bool connect(gmz::Jack from, gmz::Jack to);
    void disconnect(gmz::Jack from, gmz::Jack to);
    void unplug(gmz::In input);
    void clearPatch();
    void setPatch(const gmz::PatchBay& p);
    gmz::PatchBay getPatch() const;
    // Réglages globaux de l'ARP / SEQ (menu en phase 8). Hors lecture seulement (rendus, tests).
    void setArpSettings(const gmz::ArpSeqSettings& s) noexcept { arpSeq.setSettings(s); }

private:
    void handleMidi(const juce::MidiMessage& m) noexcept;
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
