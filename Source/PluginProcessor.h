#pragma once

#include "Voices/VoiceAllocator.h"

#include <juce_audio_processors/juce_audio_processors.h>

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
    const gmz::VoiceAllocator& getVoices() const noexcept { return voices; }

private:
    void handleMidi(const juce::MidiMessage& m) noexcept;

    juce::AudioProcessorValueTreeState state;
    std::atomic<float>* voiceModeParam = nullptr;
    std::atomic<float>* polyVoicesParam = nullptr;
    gmz::VoiceAllocator voices;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrandmotherzProcessor)
};
