#pragma once

#include "Engine/Engine.h"
#include "Engine/OutputStage.h"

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

    static constexpr int oversamplingFactor = 4;

    // Câbles déjà gérés par le moteur (aperçu de la patch bay, phase 7). Hors lecture seulement (rendus).
    void setCables(const gmz::Cables& c) noexcept { engine.setCables(c); }

private:
    void handleMidi(const juce::MidiMessage& m) noexcept;
    gmz::EngineParams readParams() const noexcept;

    // Pointeurs vers les valeurs brutes, résolus une fois (aucune recherche par nom sur le thread audio).
    struct Raw
    {
        std::atomic<float>*glide, *legatoGlide, *osc1Octave, *osc1Wave, *osc2Octave, *osc2Freq, *osc2Wave,
            *sync, *fineTune, *mixOsc1, *mixOsc2, *mixNoise, *cutoff, *resonance, *kbdTrack, *envAmt, *attack,
            *decay, *sustain, *release, *vcaMode, *volume, *voiceMode, *polyVoices, *lfoRate, *lfoWave,
            *lfoPitchAmt, *lfoCutoffAmt, *lfoPwAmt, *pitchWheel, *modWheel, *reverbMix, *reverbShock;
    };

    void readWheels() noexcept;

    juce::AudioProcessorValueTreeState state;
    Raw raw{};
    gmz::Engine engine;
    gmz::OutputStage output;
    bool shockWasOn = false;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::AudioBuffer<float> mono;
    int maxBlock = 0;
    // Molettes : la dernière source qui bouge gagne (paramètre automatisé ou MIDI).
    float lastPitchParam = 0.0f, lastModParam = 0.0f;
    int modMsb = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrandmotherzProcessor)
};
