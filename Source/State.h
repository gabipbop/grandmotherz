#pragma once

#include "Patch/PatchBay.h"
#include "Settings.h"

#include <juce_data_structures/juce_data_structures.h>

// Ce qui va dans le state et les presets, en plus des paramètres APVTS : séquences, câbles, réglages globaux.
// Format texte lisible et stable (noms snake_case) : un preset abîmé est lu au mieux, jamais rejeté en bloc.
namespace gmz::state
{
// Une séquence : « note:drapeaux » par pas, drapeaux = r (rest), t (tie), a (accent), l (legato).
juce::String encodeSequence(const Sequence& seq);
Sequence decodeSequence(const juce::String& text);

juce::ValueTree encodeSequences(const std::array<Sequence, ArpSeq::numSequences>& seqs);
std::array<Sequence, ArpSeq::numSequences> decodeSequences(const juce::ValueTree& tree);

// Câbles : enfant CABLES, un CABLE (from, to) par câble, jacks nommés (PatchBay.h).
juce::ValueTree encodePatch(const PatchBay& bay);
PatchBay decodePatch(const juce::ValueTree& cables);

// Réglages globaux : enfant SETTINGS, une propriété par réglage ; un réglage absent garde sa valeur par
// défaut.
juce::ValueTree encodeSettings(const GlobalSettings& s);
GlobalSettings decodeSettings(const juce::ValueTree& tree);
} // namespace gmz::state
