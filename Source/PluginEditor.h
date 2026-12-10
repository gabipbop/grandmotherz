#pragma once

#include "PluginProcessor.h"
#include "UI/Panel.h"

#include <juce_audio_processors/juce_audio_processors.h>

class GrandmotherzEditor final : public juce::AudioProcessorEditor
{
public:
    explicit GrandmotherzEditor(GrandmotherzProcessor&);

    void paint(juce::Graphics&) override {}
    void resized() override;

private:
    gmz::ui::Panel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrandmotherzEditor)
};
