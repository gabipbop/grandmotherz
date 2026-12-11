#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class GrandmotherzProcessor;

// Barre au-dessus du panneau : presets (usine par catégorie, utilisateur), POLY et nombre de voix, SHOCK de
// la reverb, menu engrenage des réglages globaux du firmware (et des réglages « cachés » : Legato Glide,
// triolets).
namespace gmz::ui
{
class TopBar final : public juce::Component, private juce::Timer
{
public:
    static constexpr int height = 30;

    explicit TopBar(GrandmotherzProcessor&);
    ~TopBar() override;

    std::function<void(bool)> onShift; // SHIFT verrouillé ou relâché

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshPresets();
    void loadSelected();
    void step(int delta);
    void save();
    void remove();
    void showSettings();

    GrandmotherzProcessor& processor;
    juce::ComboBox presets;
    juce::TextButton prev{"<"}, next{">"}, saveButton{"SAVE"}, deleteButton{"DEL"}, gear{"SETTINGS"};
    juce::TextButton poly{"POLY"}, shock{"SHOCK"}, shiftButton{"SHIFT"};
    juce::ComboBox voices;
    juce::ButtonParameterAttachment polyAttachment;
    juce::ComboBoxParameterAttachment voicesAttachment;
    juce::Array<juce::File> userFiles;
    juce::String shownName;
};
} // namespace gmz::ui
