// Tests de persistance (réglages globaux, câbles, séquences), du MIDI OUT et des presets.
#include "Parameters.h"
#include "PluginProcessor.h"
#include "State.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <set>

using Catch::Approx;

namespace
{
constexpr double rate = 48000.0;
constexpr int block = 512;

void prepare(GrandmotherzProcessor& p)
{
    p.setPlayConfigDetails(0, 2, rate, block);
    p.prepareToPlay(rate, block);
}

// Joue `seconds` secondes, notes MIDI (temps en secondes) ; renvoie le canal gauche et le MIDI sorti.
struct Played
{
    std::vector<float> audio;
    std::vector<juce::MidiMessage> midi;
};

Played play(GrandmotherzProcessor& p, double seconds,
            std::vector<std::pair<double, juce::MidiMessage>> events = {})
{
    Played out;
    juce::AudioBuffer<float> buffer(2, block);
    const auto blocks = static_cast<int>(seconds * rate / block);
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer midi;
        const double t0 = b * block / rate, t1 = (b + 1) * block / rate;
        for (const auto& [t, m] : events)
            if (t >= t0 && t < t1)
                midi.addEvent(m, static_cast<int>((t - t0) * rate));
        p.processBlock(buffer, midi);
        out.audio.insert(out.audio.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + block);
        for (const auto meta : midi)
            out.midi.push_back(meta.getMessage());
    }
    return out;
}

gmz::GlobalSettings unusualSettings()
{
    gmz::GlobalSettings s;
    s.engine.priority = gmz::NotePriority::low;
    s.engine.multiTrig = true;
    s.engine.osc2RangeSemitones = 12.0f;
    s.engine.pitchBendSemitones = 7.0f;
    s.engine.kbVelUnipolar = true;
    s.engine.kbOutUnipolar = true;
    s.engine.local = false;
    s.engine.voice.glideType = gmz::dsp::GlideType::exp;
    s.engine.voice.gatedGlide = false;
    s.engine.voice.multiTrigSlow = true;
    s.engine.voice.pitchVarianceCents = 25.0f;
    s.engine.voice.drift = false;
    s.arp.swing = 0.6f;
    s.arp.repeatEnds = true;
    s.arp.deferSequenceChange = true;
    s.arp.keyReset = false;
    s.arp.transposeImmediate = true;
    s.arp.transposeFromMiddleC = true;
    s.arp.clockInPpqn = 24;
    s.arp.clockInMode = gmz::ClockInMode::stepAdvance;
    s.arp.clockOutPpqn = 2;
    s.arp.clockOutAlways = true;
    s.arp.midiClockIn = gmz::MidiClockIn::clockOnly;
    s.arp.midiSongPosition = false;
    s.midi.channelIn = 5;
    s.midi.channelOut = 9;
    s.midi.clockOut = gmz::MidiClockOut::none;
    s.midi.sendNotes = false;
    s.midi.sendWheels = false;
    s.oversampling = 8;
    return s;
}

bool same(const gmz::GlobalSettings& a, const gmz::GlobalSettings& b)
{
    // Comparaison par l'encodage : chaque réglage a sa propriété.
    return gmz::state::encodeSettings(a).isEquivalentTo(gmz::state::encodeSettings(b));
}
} // namespace

TEST_CASE("Réglages globaux : chaque réglage est sauvé et rechargé", "[state][settings]")
{
    const auto s = unusualSettings();
    REQUIRE_FALSE(same(s, gmz::GlobalSettings{}));
    REQUIRE(same(gmz::state::decodeSettings(gmz::state::encodeSettings(s)), s));
    REQUIRE(gmz::state::encodeSettings(s).getNumProperties() == 30);

    GrandmotherzProcessor a;
    a.setGlobalSettings(s);
    juce::MemoryBlock saved;
    a.getStateInformation(saved);
    GrandmotherzProcessor b;
    b.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    REQUIRE(same(b.getGlobalSettings(), s));

    // Ancien state (sans SETTINGS) : défauts du firmware.
    auto tree = juce::ValueTree::fromXml(
        *juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize())));
    tree.removeChild(tree.getChildWithName("SETTINGS"), nullptr);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), old);
    b.setStateInformation(old.getData(), static_cast<int>(old.getSize()));
    REQUIRE(same(b.getGlobalSettings(), gmz::GlobalSettings{}));

    // Valeurs hors bornes (fichier abîmé) : ramenées dans la plage.
    juce::ValueTree bad("SETTINGS");
    bad.setProperty("midi_channel_out", 40, nullptr);
    bad.setProperty("oversampling", 3, nullptr);
    bad.setProperty("note_priority", -2, nullptr);
    const auto fixed = gmz::state::decodeSettings(bad);
    REQUIRE(fixed.midi.channelOut == 16);
    REQUIRE(fixed.oversampling == 4);
    REQUIRE(fixed.engine.priority == gmz::NotePriority::last);
}

TEST_CASE("Suréchantillonnage ×2 / ×4 / ×8 : changé à chaud, le son reste juste", "[settings][oversampling]")
{
    for (int factor : {2, 8, 4})
    {
        GrandmotherzProcessor p;
        prepare(p);
        auto s = p.getGlobalSettings();
        s.oversampling = factor;
        s.engine.voice.drift = false;
        p.setGlobalSettings(s); // relance prepareToPlay
        REQUIRE(p.getOversamplingFactor() == factor);
        const auto out = play(p, 1.0, {{0.0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double energy = 0.0;
        for (float v : out.audio)
        {
            REQUIRE(std::isfinite(v));
            energy += static_cast<double>(v) * v;
        }
        REQUIRE(std::sqrt(energy / static_cast<double>(out.audio.size())) > 0.01);
    }
}

TEST_CASE("MIDI : canal d'entrée, notes et molettes renvoyées sur le canal de sortie", "[midi]")
{
    GrandmotherzProcessor p;
    auto s = p.getGlobalSettings();
    s.midi.channelIn = 3;
    s.midi.channelOut = 7;
    s.midi.clockOut = gmz::MidiClockOut::none;
    p.setGlobalSettings(s);
    prepare(p);

    const auto out = play(p, 0.5,
                          {{0.0, juce::MidiMessage::noteOn(1, 40, 0.9f)}, // autre canal : ignoré
                           {0.05, juce::MidiMessage::noteOn(3, 60, 0.9f)},
                           {0.1, juce::MidiMessage::pitchWheel(3, 12000)},
                           {0.2, juce::MidiMessage::noteOff(3, 60)}});
    std::vector<int> notes;
    bool wheel = false;
    for (const auto& m : out.midi)
    {
        if (m.isNoteOnOrOff())
        {
            REQUIRE(m.getChannel() == 7);
            notes.push_back(m.isNoteOn() ? m.getNoteNumber() : -m.getNoteNumber());
        }
        if (m.isPitchWheel())
        {
            REQUIRE(m.getChannel() == 7);
            REQUIRE(m.getPitchWheelValue() == 12000);
            wheel = true;
        }
    }
    REQUIRE(notes == std::vector<int>{60, -60});
    REQUIRE(wheel);
    REQUIRE(p.getVoices().voice(0).note == 60);

    // Notes et molettes coupées.
    s.midi.sendNotes = s.midi.sendWheels = false;
    p.setGlobalSettings(s);
    const auto quiet =
        play(p, 0.2,
             {{0.0, juce::MidiMessage::noteOn(3, 62, 0.9f)}, {0.05, juce::MidiMessage::pitchWheel(3, 9000)}});
    REQUIRE(quiet.midi.empty());
}

TEST_CASE("MIDI OUT : horloge 24 PPQN, Start et Stop suivent la lecture de l'ARP", "[midi][clock]")
{
    GrandmotherzProcessor p;
    prepare(p);
    auto* play_ = p.getState().getParameter(gmz::params::arpPlay);
    auto* rateParam = p.getState().getParameter(gmz::params::arpRate);
    rateParam->setValueNotifyingHost(rateParam->convertTo0to1((120.0f - 20.0f) / 260.0f));
    play(p, 0.1, {{0.0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
    play_->setValueNotifyingHost(1.0f);
    const auto running = play(p, 2.0);
    play_->setValueNotifyingHost(0.0f);
    const auto stopped = play(p, 0.2);

    int clocks = 0, starts = 0;
    for (const auto& m : running.midi)
    {
        clocks += m.isMidiClock() ? 1 : 0;
        starts += m.isMidiStart() ? 1 : 0;
    }
    REQUIRE(starts == 1);
    // 120 BPM interne, 2 s (moins le bloc de démarrage) : 4 noires = 96 impulsions.
    REQUIRE(clocks >= 94);
    REQUIRE(clocks <= 97);
    int stops = 0;
    for (const auto& m : stopped.midi)
        stops += m.isMidiStop() ? 1 : 0;
    REQUIRE(stops == 1);
}

TEST_CASE("MIDI IN : l'horloge et Start / Stop pilotent l'ARP", "[midi][clock]")
{
    GrandmotherzProcessor p;
    prepare(p);
    std::vector<std::pair<double, juce::MidiMessage>> ev{{0.0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                                                         {0.01, juce::MidiMessage::midiStart()}};
    for (double t = 0.0; t < 1.5; t += 60.0 / 100.0 / 24.0) // 100 BPM
        ev.emplace_back(t, juce::MidiMessage::midiClock());
    play(p, 1.5, ev);
    REQUIRE(p.getArpSeq().isRunning());
    REQUIRE(p.getArpSeq().tempoBpm() == Approx(100.0).epsilon(0.02));
    play(p, 0.1, {{0.0, juce::MidiMessage::midiStop()}});
    REQUIRE_FALSE(p.getArpSeq().isRunning());
}

TEST_CASE("Presets : au moins 30 presets d'usine, noms uniques, tous les câbles valides", "[presets]")
{
    const auto& all = gmz::factoryPresets();
    REQUIRE(all.size() >= 45);
    REQUIRE(all.front().name == "Init");
    std::set<std::string> names;
    GrandmotherzProcessor p;
    for (const auto& preset : all)
    {
        INFO(preset.name);
        REQUIRE(names.insert(preset.name).second);
        for (const auto& [id, value] : preset.params)
        {
            INFO(id);
            auto* param = dynamic_cast<juce::RangedAudioParameter*>(p.getState().getParameter(id));
            REQUIRE(param != nullptr);
            const auto range = param->getNormalisableRange();
            REQUIRE(value >= range.start);
            REQUIRE(value <= range.end);
        }
        for (const auto& [id, position] : preset.knobs)
        {
            INFO(id);
            REQUIRE(p.getState().getParameter(id) != nullptr);
            REQUIRE(position >= 0.0f);
            REQUIRE(position <= 1.0f);
        }
        if (preset.category == "Patch Sheets")
            REQUIRE(preset.description.find("page PDF") != std::string::npos); // source exacte
        gmz::PatchBay bay;
        for (const auto& [from, to] : preset.cables)
            REQUIRE(bay.connect(from, to));
        REQUIRE(gmz::state::decodePatch(gmz::state::encodePatch(bay)) == bay);
    }
}

TEST_CASE("Presets : chaque preset d'usine sonne, sans clip ni silence", "[presets][render]")
{
    GrandmotherzProcessor p;
    prepare(p);
    auto& presets = p.getPresets();
    for (int i = 0; i < presets.numFactory(); ++i)
    {
        INFO(presets.factoryName(i).toStdString());
        presets.loadFactory(i);
        p.prepareToPlay(rate, block); // repart du silence
        const bool sequence = !gmz::factoryPresets()[static_cast<std::size_t>(i)].sequence.empty();
        if (sequence)
            p.getState().getParameter(gmz::params::arpPlay)->setValueNotifyingHost(1.0f);
        std::vector<std::pair<double, juce::MidiMessage>> ev;
        for (int n : {48, 55, 60})
        {
            ev.emplace_back(0.0, juce::MidiMessage::noteOn(1, n - (sequence ? 12 : 0), 0.85f));
            ev.emplace_back(1.2, juce::MidiMessage::noteOff(1, n - (sequence ? 12 : 0)));
        }
        const auto out = play(p, 1.5, ev);
        float peak = 0.0f;
        double energy = 0.0;
        for (float v : out.audio)
        {
            REQUIRE(std::isfinite(v));
            peak = std::max(peak, std::abs(v));
            energy += static_cast<double>(v) * v;
        }
        const double rms = std::sqrt(energy / static_cast<double>(out.audio.size()));
        INFO("crête " << peak << ", RMS " << rms);
        REQUIRE(peak < 0.89f); // sous le coude de l'écrêtage doux de sécurité (−1 dBFS)
        // Pas de silence : crête au-dessus de −30 dBFS, RMS au-dessus de −46 dBFS (un tom ou un pluck retombe
        // vite).
        REQUIRE(peak > 0.0316f);
        REQUIRE(rms > 0.005);
        p.getState().getParameter(gmz::params::arpPlay)->setValueNotifyingHost(0.0f);
    }
}

TEST_CASE("Presets : enregistrement utilisateur avec câbles et séquences, réglages globaux intacts",
          "[presets][user]")
{
    const auto dir =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("gmz_presets_test_" + juce::String(juce::Random::getSystemRandom().nextInt()));
    GrandmotherzProcessor a;
    a.getPresets().setUserDirectory(dir);
    a.getPresets().loadFactory(1);
    REQUIRE(a.getPresets().currentName() == juce::String(gmz::factoryPresets()[1].name));
    auto* cutoff = a.getState().getParameter(gmz::params::cutoff);
    cutoff->setValueNotifyingHost(cutoff->convertTo0to1(777.0f));
    REQUIRE(a.connect(gmz::Jack::of(gmz::Out::lfoWave), gmz::Jack::of(gmz::In::cutoff)));
    std::array<gmz::Sequence, gmz::ArpSeq::numSequences> seqs{};
    seqs[1] = gmz::state::decodeSequence("40: 43:a 47:t");
    // Séquences chargées comme par un preset, en gardant le son courant (capture + séquences).
    auto captured = a.capturePreset();
    captured.removeChild(captured.getChildWithName("SEQUENCES"), nullptr);
    captured.appendChild(gmz::state::encodeSequences(seqs), nullptr);
    a.applyPreset(captured);
    REQUIRE(a.getPresets().saveUser("Mon / Preset").wasOk());
    const auto files = a.getPresets().userPresets();
    REQUIRE(files.size() == 1);
    REQUIRE(files[0].getFileName() == juce::File::createLegalFileName("Mon / Preset") + ".gmzpreset");

    GrandmotherzProcessor b;
    b.getPresets().setUserDirectory(dir);
    auto settings = b.getGlobalSettings();
    settings.midi.channelOut = 12;
    b.setGlobalSettings(settings);
    REQUIRE(b.getPresets().loadUser(files[0]).wasOk());
    REQUIRE(b.getState().getRawParameterValue(gmz::params::cutoff)->load() == Approx(777.0f).epsilon(1.0e-3));
    REQUIRE(b.getPatch() == a.getPatch());
    REQUIRE(b.getPatch().isPatched(gmz::In::cutoff));
    const auto loaded = gmz::state::decodeSequences(b.capturePreset().getChildWithName("SEQUENCES"));
    REQUIRE(gmz::state::encodeSequence(loaded[1]) == "40: 43:a 47:t");
    REQUIRE(b.getGlobalSettings().midi.channelOut == 12); // un preset ne touche pas aux réglages globaux
    REQUIRE(b.getPresets().currentName() == files[0].getFileNameWithoutExtension());

    // Preset d'usine : les paramètres absents reviennent à leur défaut, les câbles du preset remplacent les
    // autres.
    b.getPresets().loadFactory(0);
    REQUIRE(b.getState().getRawParameterValue(gmz::params::cutoff)->load() ==
            Approx(1200.0f).epsilon(1.0e-3));
    REQUIRE(b.getPatch().empty());

    REQUIRE(b.getPresets().deleteUser(files[0]).wasOk());
    REQUIRE(b.getPresets().userPresets().isEmpty());
    REQUIRE_FALSE(b.getPresets().deleteUser(juce::File("/etc/hosts")).wasOk());
    REQUIRE_FALSE(b.getPresets().loadUser(dir.getChildFile("absent.gmzpreset")).wasOk());
    dir.deleteRecursively();
}

TEST_CASE("Presets : programmes de l'hôte = presets d'usine", "[presets][programs]")
{
    GrandmotherzProcessor p;
    REQUIRE(p.getNumPrograms() == static_cast<int>(gmz::factoryPresets().size()));
    REQUIRE(p.getProgramName(0) == "Init");
    p.setCurrentProgram(3);
    REQUIRE(p.getCurrentProgram() == 3);
    REQUIRE(p.getPresets().currentName() == p.getProgramName(3));
    juce::MemoryBlock saved;
    p.getStateInformation(saved);
    GrandmotherzProcessor q;
    q.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    REQUIRE(q.getPresets().currentName() == p.getProgramName(3));
    REQUIRE(q.getCurrentProgram() == 3); // retrouvé par son nom
}
