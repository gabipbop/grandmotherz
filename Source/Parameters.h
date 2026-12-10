#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// IDs APVTS en snake_case, jamais renommés après la v1 (§14 de la spec).
// Le squelette ne déclare que les réglages structurants ; les modules arrivent phase par phase.
namespace gmz::params
{
inline constexpr const char* voiceMode = "voice_mode";
inline constexpr const char* polyVoices = "poly_voices";
inline constexpr const char* volume = "volume";

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{voiceMode, 1}, "Voice Mode",
                                                      StringArray{"MONO", "POLY"}, 0));
    layout.add(std::make_unique<AudioParameterInt>(ParameterID{polyVoices, 1}, "Poly Voices", 2, 8, 6));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{volume, 1}, "Volume",
                                                     NormalisableRange<float>(0.0f, 1.0f), 0.7f));
    return layout;
}
} // namespace gmz::params
