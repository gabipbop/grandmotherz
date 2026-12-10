#include "UI/TopBar.h"

#include "Parameters.h"
#include "PluginProcessor.h"

namespace gmz::ui
{
namespace
{
constexpr int userIdBase = 1000;

// Les textes de l'interface sont en UTF-8 (accents) : juce::String(const char*) n'accepte que l'ASCII.
juce::String fr(const char* text)
{
    return juce::String::fromUTF8(text);
}

juce::RangedAudioParameter& param(GrandmotherzProcessor& p, const char* id)
{
    auto* r = p.getState().getParameter(id);
    jassert(r != nullptr);
    return *r;
}

void styleButton(juce::TextButton& b)
{
    b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff242424));
    b.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffc8321e));
    b.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffe8e6e0));
    b.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
}
} // namespace

TopBar::TopBar(GrandmotherzProcessor& p)
    : processor(p), polyAttachment(param(p, params::voiceMode), poly),
      voicesAttachment(param(p, params::polyVoices), voices)
{
    for (auto* b : {&prev, &next, &saveButton, &deleteButton, &gear, &poly, &shock, &shiftButton})
    {
        styleButton(*b);
        addAndMakeVisible(*b);
    }
    poly.setClickingTogglesState(true);
    poly.setTooltip("Mode POLY (extension) : chaque note a sa voix");
    shock.setTooltip(fr("Secoue la reverb à ressort"));
    shiftButton.setClickingTogglesState(true);
    shiftButton.setTooltip(
        fr("SHIFT : potards en réglage fin, PLAY / HOLD / TAP deviennent TIE / REST / ACCENT"));
    shiftButton.onClick = [this]
    {
        if (onShift)
            onShift(shiftButton.getToggleState());
    };
    shock.onStateChange = [this]
    {
        const float v = shock.isDown() ? 1.0f : 0.0f;
        auto& s = param(processor, params::reverbShock);
        if (!juce::approximatelyEqual(s.getValue(), v))
            s.setValueNotifyingHost(v);
    };
    for (int v = 2; v <= 8; ++v)
        voices.addItem(juce::String(v) + " voix", v - 1);
    voicesAttachment.sendInitialUpdate();
    addAndMakeVisible(voices);

    presets.setTextWhenNothingSelected("Init");
    presets.onChange = [this] { loadSelected(); };
    addAndMakeVisible(presets);
    prev.onClick = [this] { step(-1); };
    next.onClick = [this] { step(1); };
    saveButton.onClick = [this] { save(); };
    deleteButton.onClick = [this] { remove(); };
    gear.onClick = [this] { showSettings(); };
    for (auto* c : {&presets, &voices})
    {
        c->setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1a1a1a));
        c->setColour(juce::ComboBox::textColourId, juce::Colour(0xffe8e6e0));
        c->setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff4a4a4a));
    }
    refreshPresets();
    startTimerHz(4);
}

TopBar::~TopBar()
{
    stopTimer();
}

void TopBar::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0e0e0e));
    g.setColour(juce::Colour(0xff3a3a3a));
    g.drawHorizontalLine(getHeight() - 1, 0.0f, static_cast<float>(getWidth()));
}

void TopBar::resized()
{
    auto r = getLocalBounds().reduced(8, 4);
    gear.setBounds(r.removeFromRight(78));
    r.removeFromRight(8);
    shock.setBounds(r.removeFromRight(60));
    r.removeFromRight(8);
    voices.setBounds(r.removeFromRight(78));
    r.removeFromRight(4);
    poly.setBounds(r.removeFromRight(52));
    prev.setBounds(r.removeFromLeft(24));
    r.removeFromLeft(2);
    presets.setBounds(r.removeFromLeft(260));
    r.removeFromLeft(2);
    next.setBounds(r.removeFromLeft(24));
    r.removeFromLeft(8);
    saveButton.setBounds(r.removeFromLeft(52));
    r.removeFromLeft(4);
    deleteButton.setBounds(r.removeFromLeft(44));
    r.removeFromLeft(16);
    shiftButton.setBounds(r.removeFromLeft(56));
}

void TopBar::refreshPresets()
{
    auto& pm = processor.getPresets();
    presets.clear(juce::dontSendNotification);
    juce::String category;
    for (int i = 0; i < pm.numFactory(); ++i)
    {
        if (pm.factoryCategory(i) != category)
        {
            category = pm.factoryCategory(i);
            presets.addSectionHeading(category);
        }
        presets.addItem(pm.factoryName(i), i + 1);
    }
    userFiles = pm.userPresets();
    if (!userFiles.isEmpty())
    {
        presets.addSectionHeading("User");
        for (int i = 0; i < userFiles.size(); ++i)
            presets.addItem(userFiles[i].getFileNameWithoutExtension(), userIdBase + i);
    }
    shownName = pm.currentName();
    const int factory = pm.currentFactory();
    if (factory >= 0)
        presets.setSelectedId(factory + 1, juce::dontSendNotification);
    else
        presets.setText(shownName, juce::dontSendNotification);
    deleteButton.setEnabled(factory < 0 && userFiles.contains(pm.userDirectory().getChildFile(
                                               shownName + PresetManager::extension)));
}

void TopBar::timerCallback()
{
    // Un preset chargé ailleurs (programme de l'hôte, state rechargé) : la barre suit.
    if (processor.getPresets().currentName() != shownName)
        refreshPresets();
}

void TopBar::loadSelected()
{
    const int id = presets.getSelectedId();
    auto& pm = processor.getPresets();
    if (id >= userIdBase && id - userIdBase < userFiles.size())
        pm.loadUser(userFiles[id - userIdBase]);
    else if (id > 0)
        pm.loadFactory(id - 1);
    refreshPresets();
}

void TopBar::step(int delta)
{
    // Parcourt usine puis utilisateur, dans l'ordre du menu.
    juce::Array<int> ids;
    for (int i = 0; i < presets.getNumItems(); ++i)
        ids.add(presets.getItemId(i));
    if (ids.isEmpty())
        return;
    const int at = ids.indexOf(presets.getSelectedId());
    const int target = at < 0 ? 0 : (at + delta + ids.size()) % ids.size();
    presets.setSelectedId(ids[target]); // déclenche loadSelected
}

void TopBar::save()
{
    auto* w =
        new juce::AlertWindow("Enregistrer le preset", "Nom du preset :", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor("name", processor.getPresets().currentFactory() >= 0 ? juce::String() : shownName);
    w->addButton("Enregistrer", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Annuler", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<TopBar> safe(this);
    w->enterModalState(true,
                       juce::ModalCallbackFunction::create(
                           [safe, w](int result)
                           {
                               if (safe == nullptr || result != 1)
                                   return;
                               const auto name = w->getTextEditorContents("name");
                               const auto r = safe->processor.getPresets().saveUser(name);
                               if (r.failed())
                                   juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                                                    .withTitle(fr("Preset non enregistré"))
                                                                    .withMessage(r.getErrorMessage())
                                                                    .withButton("OK"),
                                                                nullptr);
                               safe->refreshPresets();
                           }),
                       true);
}

void TopBar::remove()
{
    const auto file =
        processor.getPresets().userDirectory().getChildFile(shownName + PresetManager::extension);
    if (!file.existsAsFile())
        return;
    juce::Component::SafePointer<TopBar> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                     .withTitle("Supprimer le preset")
                                     .withMessage(fr("« ") + shownName + fr(" » ira à la corbeille."))
                                     .withButton("Supprimer")
                                     .withButton("Annuler"),
                                 [safe, file](int result)
                                 {
                                     if (safe == nullptr || result != 1)
                                         return;
                                     safe->processor.getPresets().deleteUser(file);
                                     safe->processor.getPresets().setCurrentName("Init");
                                     safe->refreshPresets();
                                 });
}

void TopBar::showSettings()
{
    using juce::PopupMenu;
    auto& proc = processor;
    const auto s = proc.getGlobalSettings();
    // Chaque entrée modifie une copie des réglages et la renvoie au processor.
    auto change = [&proc](std::function<void(GlobalSettings&)> f)
    {
        return [&proc, f]
        {
            auto copy = proc.getGlobalSettings();
            f(copy);
            proc.setGlobalSettings(copy);
        };
    };
    auto flag = [&](PopupMenu& m, const juce::String& text, bool value,
                    std::function<void(GlobalSettings&, bool)> set)
    { m.addItem(text, true, value, change([set, value](GlobalSettings& g) { set(g, !value); })); };
    auto paramFlag = [&proc](PopupMenu& m, const juce::String& text, const char* id)
    {
        auto& p = param(proc, id);
        const bool on = p.getValue() > 0.5f;
        m.addItem(text, true, on, [&p, on] { p.setValueNotifyingHost(on ? 0.0f : 1.0f); });
    };

    PopupMenu engine, glide, arp, clock, midi, os;
    {
        PopupMenu prio;
        const char* names[] = {"Dernière note", "Note la plus grave", "Note la plus aiguë"};
        for (int i = 0; i < 3; ++i)
            prio.addItem(
                fr(names[i]), true, static_cast<int>(s.engine.priority) == i,
                change([i](GlobalSettings& g) { g.engine.priority = static_cast<NotePriority>(i); }));
        engine.addSubMenu(fr("Priorité de note"), prio);
        flag(engine, "Multi Trig", s.engine.multiTrig,
             [](GlobalSettings& g, bool v) { g.engine.multiTrig = v; });
        flag(engine, "Multi Trig lent", s.engine.voice.multiTrigSlow,
             [](GlobalSettings& g, bool v) { g.engine.voice.multiTrigSlow = v; });
        PopupMenu range, bend, variance;
        for (int st : {2, 5, 7, 12, 18})
            range.addItem(
                juce::String(st) + " demi-tons", true, juce::roundToInt(s.engine.osc2RangeSemitones) == st,
                change([st](GlobalSettings& g) { g.engine.osc2RangeSemitones = static_cast<float>(st); }));
        engine.addSubMenu("Plage d'OSC 2 FREQUENCY", range);
        for (int st : {0, 1, 2, 3, 5, 7, 12})
            bend.addItem(
                st == 0 ? juce::String("Off") : juce::String(st) + " demi-tons", true,
                juce::roundToInt(s.engine.pitchBendSemitones) == st,
                change([st](GlobalSettings& g) { g.engine.pitchBendSemitones = static_cast<float>(st); }));
        engine.addSubMenu("Plage du pitch bend", bend);
        for (int c : {0, 5, 10, 20, 40})
            variance.addItem(c == 0 ? juce::String("Off") : fr("±") + juce::String(c) + " cents", true,
                             juce::roundToInt(s.engine.voice.pitchVarianceCents) == c,
                             change([c](GlobalSettings& g)
                                    { g.engine.voice.pitchVarianceCents = static_cast<float>(c); }));
        engine.addSubMenu("Pitch variance", variance);
        flag(engine, "Drift des oscillateurs", s.engine.voice.drift,
             [](GlobalSettings& g, bool v) { g.engine.voice.drift = v; });
        flag(engine, "KB OUT 0..+10 V", s.engine.kbOutUnipolar,
             [](GlobalSettings& g, bool v) { g.engine.kbOutUnipolar = v; });
        flag(engine, "KB VEL OUT 0..+10 V", s.engine.kbVelUnipolar,
             [](GlobalSettings& g, bool v) { g.engine.kbVelUnipolar = v; });
        flag(engine, "LOCAL", s.engine.local, [](GlobalSettings& g, bool v) { g.engine.local = v; });
    }
    {
        const char* names[] = {"Temps constant (LCR)", "Temps linéaire (LCT)", "Exponentiel"};
        for (int i = 0; i < 3; ++i)
            glide.addItem(fr(names[i]), true, static_cast<int>(s.engine.voice.glideType) == i,
                          change([i](GlobalSettings& g)
                                 { g.engine.voice.glideType = static_cast<dsp::GlideType>(i); }));
        glide.addSeparator();
        flag(glide, "Gated glide", s.engine.voice.gatedGlide,
             [](GlobalSettings& g, bool v) { g.engine.voice.gatedGlide = v; });
        paramFlag(glide, "Legato glide", params::legatoGlide);
    }
    {
        paramFlag(arp, "Triolets", params::arpTriplet);
        PopupMenu swing;
        for (int pct : {50, 54, 58, 62, 66, 70, 75})
            swing.addItem(
                juce::String(pct) + " %", true, juce::roundToInt(s.arp.swing * 100.0f) == pct,
                change([pct](GlobalSettings& g) { g.arp.swing = static_cast<float>(pct) / 100.0f; }));
        arp.addSubMenu("Swing", swing);
        flag(arp, fr("Répéter les extrémités (aller-retour)"), s.arp.repeatEnds,
             [](GlobalSettings& g, bool v) { g.arp.repeatEnds = v; });
        flag(arp, fr("Changer de séquence en fin de séquence"), s.arp.deferSequenceChange,
             [](GlobalSettings& g, bool v) { g.arp.deferSequenceChange = v; });
        flag(arp, "Nouvelle touche : le temps repart", s.arp.keyReset,
             [](GlobalSettings& g, bool v) { g.arp.keyReset = v; });
        flag(arp, fr("Transposition immédiate"), s.arp.transposeImmediate,
             [](GlobalSettings& g, bool v) { g.arp.transposeImmediate = v; });
        flag(arp, "Transposer depuis le do central", s.arp.transposeFromMiddleC,
             [](GlobalSettings& g, bool v) { g.arp.transposeFromMiddleC = v; });
    }
    {
        PopupMenu inPpqn, outPpqn, mode;
        for (int n : {1, 2, 4, 8, 12, 24, 48})
        {
            inPpqn.addItem(juce::String(n) + " PPQN", true, s.arp.clockInPpqn == n,
                           change([n](GlobalSettings& g) { g.arp.clockInPpqn = n; }));
            outPpqn.addItem(juce::String(n) + " PPQN", true, s.arp.clockOutPpqn == n,
                            change([n](GlobalSettings& g) { g.arp.clockOutPpqn = n; }));
        }
        mode.addItem("Horloge", true, s.arp.clockInMode == ClockInMode::clock,
                     change([](GlobalSettings& g) { g.arp.clockInMode = ClockInMode::clock; }));
        mode.addItem("Avance d'un pas", true, s.arp.clockInMode == ClockInMode::stepAdvance,
                     change([](GlobalSettings& g) { g.arp.clockInMode = ClockInMode::stepAdvance; }));
        clock.addSubMenu("CLOCK IN : PPQN", inPpqn);
        clock.addSubMenu("CLOCK IN : mode", mode);
        clock.addSubMenu("CLOCK OUT : PPQN", outPpqn);
        flag(clock, fr("CLOCK OUT même à l'arrêt"), s.arp.clockOutAlways,
             [](GlobalSettings& g, bool v) { g.arp.clockOutAlways = v; });
    }
    {
        PopupMenu chIn, chOut, clkIn, clkOut;
        chIn.addItem("Tous", true, s.midi.channelIn == 0,
                     change([](GlobalSettings& g) { g.midi.channelIn = 0; }));
        for (int c = 1; c <= 16; ++c)
        {
            chIn.addItem(juce::String(c), true, s.midi.channelIn == c,
                         change([c](GlobalSettings& g) { g.midi.channelIn = c; }));
            chOut.addItem(juce::String(c), true, s.midi.channelOut == c,
                          change([c](GlobalSettings& g) { g.midi.channelOut = c; }));
        }
        midi.addSubMenu(fr("Canal d'entrée"), chIn);
        midi.addSubMenu("Canal de sortie", chOut);
        const char* inNames[] = {"Horloge + Start / Stop", "Horloge seule", "Ignorée"};
        const char* outNames[] = {"Horloge + Start / Stop", "Horloge seule", "Rien"};
        for (int i = 0; i < 3; ++i)
        {
            clkIn.addItem(
                fr(inNames[i]), true, static_cast<int>(s.arp.midiClockIn) == i,
                change([i](GlobalSettings& g) { g.arp.midiClockIn = static_cast<MidiClockIn>(i); }));
            clkOut.addItem(
                fr(outNames[i]), true, static_cast<int>(s.midi.clockOut) == i,
                change([i](GlobalSettings& g) { g.midi.clockOut = static_cast<MidiClockOut>(i); }));
        }
        midi.addSubMenu(fr("Horloge MIDI reçue"), clkIn);
        midi.addSubMenu(fr("Horloge MIDI envoyée"), clkOut);
        flag(midi, "Song Position Pointer", s.arp.midiSongPosition,
             [](GlobalSettings& g, bool v) { g.arp.midiSongPosition = v; });
        flag(midi, "Envoyer les notes", s.midi.sendNotes,
             [](GlobalSettings& g, bool v) { g.midi.sendNotes = v; });
        flag(midi, "Envoyer les molettes", s.midi.sendWheels,
             [](GlobalSettings& g, bool v) { g.midi.sendWheels = v; });
    }
    for (int f : {2, 4, 8})
        os.addItem(fr("×") + juce::String(f), true, s.oversampling == f,
                   change([f](GlobalSettings& g) { g.oversampling = f; }));

    PopupMenu menu;
    menu.addSectionHeader(fr("Réglages globaux (firmware 1.1.3)"));
    menu.addSubMenu("Clavier et oscillateurs", engine);
    menu.addSubMenu("Glide", glide);
    menu.addSubMenu("ARP / SEQ", arp);
    menu.addSubMenu("CLOCK IN / OUT", clock);
    menu.addSubMenu("MIDI", midi);
    menu.addSubMenu(fr("Suréchantillonnage"), os);
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&gear));
}
} // namespace gmz::ui
