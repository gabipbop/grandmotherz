#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"

GrandmotherzProcessor::GrandmotherzProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Instrument In", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "GRANDMOTHERZ", gmz::params::createLayout())
{
    voiceModeParam = state.getRawParameterValue(gmz::params::voiceMode);
    polyVoicesParam = state.getRawParameterValue(gmz::params::polyVoices);
}

void GrandmotherzProcessor::prepareToPlay(double, int)
{
    voices.allNotesOff();
}

bool GrandmotherzProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

void GrandmotherzProcessor::handleMidi(const juce::MidiMessage& m) noexcept
{
    if (m.isNoteOn())
        voices.noteOn(m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        voices.noteOff(m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        voices.allNotesOff();
}

void GrandmotherzProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const auto mode = voiceModeParam->load() > 0.5f ? gmz::VoiceMode::poly : gmz::VoiceMode::mono;
    voices.configure(mode, static_cast<int>(polyVoicesParam->load()));

    for (const auto meta : midi)
        handleMidi(meta.getMessage());

    // Squelette (phase 2) : pas encore de voix audio, le plugin sort du silence.
    buffer.clear();
}

juce::AudioProcessorEditor* GrandmotherzProcessor::createEditor()
{
    return new GrandmotherzEditor(*this);
}

void GrandmotherzProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void GrandmotherzProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(state.state.getType()))
            state.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GrandmotherzProcessor();
}
