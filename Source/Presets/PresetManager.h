#pragma once

#include "Patch/PatchBay.h"

#include <juce_data_structures/juce_data_structures.h>
#include <string>
#include <utility>
#include <vector>

// Presets : le son (paramètres, câbles, séquences), jamais les réglages globaux.
// Arbre d'un preset : GRANDMOTHERZ_PRESET (name, category) avec PARAMS (une propriété par paramètre, en
// unités réelles ; un paramètre absent prend sa valeur par défaut), KNOBS (facultatif : positions de knob
// 0..1, prioritaires sur PARAMS), CABLES, et SEQUENCES (facultatif : un preset sans séquence garde celles en
// mémoire, comme le hardware).
namespace gmz
{
// Ce qui reçoit et fournit les presets (le processor).
class PresetTarget
{
public:
    virtual ~PresetTarget() = default;
    virtual juce::ValueTree capturePreset() = 0;
    virtual void applyPreset(const juce::ValueTree& preset) = 0;
};

// Preset d'usine, écrit en données (Presets/FactoryPresets.cpp).
struct FactoryPreset
{
    std::string name;
    std::string category;
    std::vector<std::pair<std::string, float>> params; // les autres : valeur par défaut
    std::vector<std::pair<Jack, Jack>> cables{};
    // Séquence au format « note:drapeaux » (State.h), rangée à l'emplacement choisi par arp_oct_seq (1 par
    // défaut) ; vide = séquences gardées.
    std::string sequence{};
    // Positions de knob 0..1 (7 h = 0, 12 h = 0,5, 5 h = 1), pour les feuilles de patch lues sur le panneau.
    std::vector<std::pair<std::string, float>> knobs{};
    std::string description{}; // source et interprétations
};

const std::vector<FactoryPreset>& factoryPresets();
juce::ValueTree toTree(const FactoryPreset& preset);

class PresetManager
{
public:
    static constexpr const char* extension = ".gmzpreset";

    explicit PresetManager(PresetTarget& target, juce::File userDirectory = defaultUserDirectory());

    // ~/Library/Application Support/Raw Powa Studio/GRANDMOTHERZ/Presets (créé au premier enregistrement).
    static juce::File defaultUserDirectory();
    void setUserDirectory(const juce::File& dir) { userDir = dir; }
    const juce::File& userDirectory() const noexcept { return userDir; }

    int numFactory() const;
    juce::String factoryName(int index) const;
    juce::String factoryCategory(int index) const;
    juce::String factoryDescription(int index) const;
    void loadFactory(int index);

    // Presets utilisateur : un fichier XML par preset. Enregistrer sous un nom existant le remplace.
    juce::Result saveUser(const juce::String& name);
    juce::Array<juce::File> userPresets() const;
    juce::Result loadUser(const juce::File& file);
    juce::Result deleteUser(const juce::File& file); // vers la corbeille

    juce::String currentName() const { return current; }
    int currentFactory() const noexcept { return factoryIndex; } // −1 : preset utilisateur ou rien
    // Nom relu dans un state : un preset d'usine retrouve son numéro (programme de l'hôte).
    void setCurrentName(const juce::String& name);

private:
    PresetTarget& target;
    juce::File userDir;
    juce::String current{"Init"};
    int factoryIndex = 0;
};
} // namespace gmz
