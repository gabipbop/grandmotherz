#include "Presets/PresetManager.h"

#include "State.h"

#include <juce_core/juce_core.h>

namespace gmz
{
juce::ValueTree toTree(const FactoryPreset& preset)
{
    juce::ValueTree tree("GRANDMOTHERZ_PRESET");
    tree.setProperty("name", juce::String(preset.name), nullptr);
    tree.setProperty("category", juce::String(preset.category), nullptr);
    if (!preset.description.empty())
        tree.setProperty("description", juce::String::fromUTF8(preset.description.c_str()), nullptr);
    juce::ValueTree params("PARAMS");
    int slot = 0;
    for (const auto& [id, value] : preset.params)
    {
        params.setProperty(juce::Identifier(id), value, nullptr);
        if (id == "arp_oct_seq")
            slot = juce::jlimit(0, ArpSeq::numSequences - 1, juce::roundToInt(value));
    }
    tree.appendChild(params, nullptr);
    if (!preset.knobs.empty())
    {
        juce::ValueTree knobs("KNOBS");
        for (const auto& [id, position] : preset.knobs)
            knobs.setProperty(juce::Identifier(id), position, nullptr);
        tree.appendChild(knobs, nullptr);
    }
    PatchBay bay;
    for (const auto& [from, to] : preset.cables)
    {
        [[maybe_unused]] const bool ok = bay.connect(from, to);
        jassert(ok); // câble impossible dans les données d'usine
    }
    tree.appendChild(state::encodePatch(bay), nullptr);
    if (!preset.sequence.empty())
    {
        std::array<Sequence, ArpSeq::numSequences> seqs{};
        seqs[static_cast<std::size_t>(slot)] = state::decodeSequence(juce::String(preset.sequence));
        tree.appendChild(state::encodeSequences(seqs), nullptr);
    }
    return tree;
}

PresetManager::PresetManager(PresetTarget& t, juce::File userDirectory)
    : target(t), userDir(std::move(userDirectory))
{
}

juce::File PresetManager::defaultUserDirectory()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support/Raw Powa Studio/GRANDMOTHERZ/Presets");
}

int PresetManager::numFactory() const
{
    return static_cast<int>(factoryPresets().size());
}

juce::String PresetManager::factoryName(int index) const
{
    if (index < 0 || index >= numFactory())
        return {};
    return factoryPresets()[static_cast<std::size_t>(index)].name;
}

juce::String PresetManager::factoryCategory(int index) const
{
    if (index < 0 || index >= numFactory())
        return {};
    return factoryPresets()[static_cast<std::size_t>(index)].category;
}

juce::String PresetManager::factoryDescription(int index) const
{
    return juce::isPositiveAndBelow(index, numFactory())
               ? juce::String::fromUTF8(factoryPresets()[static_cast<std::size_t>(index)].description.c_str())
               : juce::String();
}

void PresetManager::loadFactory(int index)
{
    if (index < 0 || index >= numFactory())
        return;
    target.applyPreset(toTree(factoryPresets()[static_cast<std::size_t>(index)]));
    current = factoryName(index);
    factoryIndex = index;
}

void PresetManager::setCurrentName(const juce::String& name)
{
    current = name;
    factoryIndex = -1;
    for (int i = 0; i < numFactory(); ++i)
        if (factoryName(i) == name)
            factoryIndex = i;
}

juce::Result PresetManager::saveUser(const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName(name.trim());
    if (clean.isEmpty())
        return juce::Result::fail("Nom de preset vide");
    if (!userDir.createDirectory())
        return juce::Result::fail("Impossible de créer " + userDir.getFullPathName());
    auto tree = target.capturePreset();
    tree.setProperty("name", clean, nullptr);
    tree.setProperty("category", "User", nullptr);
    const auto xml = tree.createXml();
    const auto file = userDir.getChildFile(clean + extension);
    if (xml == nullptr || !xml->writeTo(file))
        return juce::Result::fail("Impossible d'écrire " + file.getFullPathName());
    current = clean;
    factoryIndex = -1;
    return juce::Result::ok();
}

juce::Array<juce::File> PresetManager::userPresets() const
{
    auto files = userDir.findChildFiles(juce::File::findFiles, false, juce::String("*") + extension);
    files.sort();
    return files;
}

juce::Result PresetManager::loadUser(const juce::File& file)
{
    const auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName("GRANDMOTHERZ_PRESET"))
        return juce::Result::fail("Preset illisible : " + file.getFileName());
    target.applyPreset(juce::ValueTree::fromXml(*xml));
    current = file.getFileNameWithoutExtension();
    factoryIndex = -1;
    return juce::Result::ok();
}

juce::Result PresetManager::deleteUser(const juce::File& file)
{
    if (!file.isAChildOf(userDir) || !file.hasFileExtension(extension))
        return juce::Result::fail("Pas un preset utilisateur : " + file.getFullPathName());
    return file.moveToTrash() ? juce::Result::ok() : juce::Result::fail("Suppression impossible");
}
} // namespace gmz
