#pragma once

#include "PluginProcessor.h"
#include "UI/Panel.h"
#include "UI/TopBar.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Barre des presets et réglages au-dessus du panneau ; le tout est posé dans un repère fixe (contentWidth ×
// contentHeight) puis mis à l'échelle de la fenêtre (50 à 200 %, proportions fixes).
class GrandmotherzEditor final : public juce::AudioProcessorEditor
{
public:
    static constexpr int contentWidth = gmz::ui::Panel::baseWidth;
    static constexpr int contentHeight = gmz::ui::Panel::baseHeight + gmz::ui::TopBar::height;

    explicit GrandmotherzEditor(GrandmotherzProcessor&);

    void paint(juce::Graphics&) override {}
    void resized() override;

private:
    juce::Component content;
    gmz::ui::TopBar topBar;
    gmz::ui::Panel panel;
    juce::TooltipWindow tooltips{this, 600};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrandmotherzEditor)
};
