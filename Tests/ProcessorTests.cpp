#include "Parameters.h"
#include "PluginProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    return Catch::Session().run(argc, argv);
}

TEST_CASE("Le processor se tait sans note et sonne avec le patch init", "[processor]")
{
    GrandmotherzProcessor p;
    p.setPlayConfigDetails(0, 2, 48000.0, 512);
    p.prepareToPlay(48000.0, 512);

    juce::AudioBuffer<float> buffer(2, 512);
    juce::MidiBuffer midi;
    p.processBlock(buffer, midi);
    REQUIRE(buffer.getMagnitude(0, 512) == 0.0f); // tous les canaux

    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 100);
    float peak = 0.0f;
    for (int block = 0; block < 20; ++block)
    {
        p.processBlock(buffer, midi);
        midi.clear();
        peak = std::max(peak, buffer.getMagnitude(0, 0, 512));
        REQUIRE(buffer.getMagnitude(1, 0, 512) == buffer.getMagnitude(0, 0, 512)); // mono dupliqué
    }
    REQUIRE(p.getVoices().voice(0).gate);
    REQUIRE(p.getVoices().voice(0).note == 60);
    REQUIRE(peak > 0.05f);
    REQUIRE(peak < 1.0f);
}

TEST_CASE("Le processor accepte un bloc plus grand que prévu", "[processor]")
{
    GrandmotherzProcessor p;
    p.prepareToPlay(48000.0, 64);
    juce::AudioBuffer<float> buffer(2, 1000);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.8f), 900);
    p.processBlock(buffer, midi);
    REQUIRE(p.getVoices().voice(0).note == 48);
}

TEST_CASE("Le mode POLY répartit les notes sur plusieurs voix", "[processor]")
{
    GrandmotherzProcessor p;
    p.prepareToPlay(48000.0, 256);
    p.getState().getParameter(gmz::params::voiceMode)->setValueNotifyingHost(1.0f);

    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    for (int n : {60, 64, 67})
        midi.addEvent(juce::MidiMessage::noteOn(1, n, 0.8f), 0);
    p.processBlock(buffer, midi);

    int held = 0;
    for (int i = 0; i < p.getVoices().activeVoiceCount(); ++i)
        if (p.getVoices().voice(i).gate)
            ++held;
    REQUIRE(held == 3);
}

TEST_CASE("L'état se sauvegarde et se recharge", "[processor]")
{
    GrandmotherzProcessor a;
    a.getState().getParameter(gmz::params::volume)->setValueNotifyingHost(0.25f);
    juce::MemoryBlock block;
    a.getStateInformation(block);

    GrandmotherzProcessor b;
    b.setStateInformation(block.getData(), static_cast<int>(block.getSize()));
    REQUIRE(b.getState().getRawParameterValue(gmz::params::volume)->load() == 0.25f);
}

TEST_CASE("Molettes : pitch bend et CC1/CC33 en MIDI, puis automation", "[processor][mod]")
{
    GrandmotherzProcessor p;
    p.prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;

    midi.addEvent(juce::MidiMessage::pitchWheel(1, 16383), 0);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 127), 10);
    p.processBlock(buffer, midi);
    REQUIRE(p.getEngine().getPitchWheel() == 1.0f);
    REQUIRE(p.getEngine().getModWheel() == 1.0f);

    midi.clear();
    midi.addEvent(juce::MidiMessage::pitchWheel(1, 0), 0);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 64), 0);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 33, 0), 1);
    p.processBlock(buffer, midi);
    REQUIRE(p.getEngine().getPitchWheel() == -1.0f);
    REQUIRE(p.getEngine().getModWheel() == Catch::Approx(64.0 * 128.0 / 16383.0));

    // Une valeur reçue en MIDI tient tant que le paramètre ne bouge pas ; l'automation reprend la main
    // ensuite.
    midi.clear();
    p.processBlock(buffer, midi);
    REQUIRE(p.getEngine().getPitchWheel() == -1.0f);
    p.getState().getParameter(gmz::params::modWheel)->setValueNotifyingHost(0.25f);
    p.processBlock(buffer, midi);
    REQUIRE(p.getEngine().getModWheel() == 0.25f);
}

namespace
{
void setParam(GrandmotherzProcessor& p, const char* id, float value)
{
    auto* param = p.getState().getParameter(id);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

void playBlocks(GrandmotherzProcessor& p, juce::MidiBuffer& midi, int blocks)
{
    juce::AudioBuffer<float> buffer(2, 512);
    for (int b = 0; b < blocks; ++b)
    {
        p.processBlock(buffer, midi);
        midi.clear();
    }
}
} // namespace

TEST_CASE("ARP / SEQ : séquence enregistrée au clavier MIDI, sauvegardée dans le state",
          "[processor][arpseq]")
{
    GrandmotherzProcessor a;
    a.prepareToPlay(48000.0, 512);
    setParam(a, gmz::params::arpMode, 2.0f); // REC
    juce::MidiBuffer midi;
    int t = 0;
    for (int n : {36, 39, 43})
    {
        midi.addEvent(juce::MidiMessage::noteOn(1, n, 0.8f), t);
        midi.addEvent(juce::MidiMessage::noteOff(1, n), t + 50);
        t += 100;
    }
    playBlocks(a, midi, 1);
    setParam(a, gmz::params::arpRest, 1.0f); // REST en bouton
    playBlocks(a, midi, 2);
    REQUIRE(a.getArpSeq().sequence(0).length == 4);
    REQUIRE(a.getArpSeq().sequence(0).steps[3].rest);

    juce::MemoryBlock block;
    a.getStateInformation(block);
    GrandmotherzProcessor b;
    b.setStateInformation(block.getData(), static_cast<int>(block.getSize()));
    b.prepareToPlay(48000.0, 512);
    playBlocks(b, midi, 1);
    const auto& seq = b.getArpSeq().sequence(0);
    REQUIRE(seq.length == 4);
    REQUIRE(seq.steps[0].note == 36);
    REQUIRE(seq.steps[2].note == 43);
    REQUIRE(seq.steps[3].rest);
    REQUIRE(b.getState().getRawParameterValue(gmz::params::arpMode)->load() == 2.0f);
}

TEST_CASE("ARP en POLY : l'arp reste mono et tourne sur les voix", "[processor][arpseq]")
{
    GrandmotherzProcessor p;
    p.prepareToPlay(48000.0, 512);
    setParam(p, gmz::params::voiceMode, 1.0f);
    setParam(p, gmz::params::polyVoices, 4.0f);
    setParam(p, gmz::params::release, 2.0f); // releases longues : les voix précédentes sonnent encore
    setParam(p, gmz::params::arpRate, 1.0f); // 280 pas/min
    setParam(p, gmz::params::arpPlay, 1.0f);
    juce::MidiBuffer midi;
    for (int n : {60, 64, 67, 71})
        midi.addEvent(juce::MidiMessage::noteOn(1, n, 0.8f), 0);
    playBlocks(p, midi, 80); // ≈ 0,85 s : 4 pas, 4 notes différentes
    int held = 0, used = 0;
    for (int i = 0; i < 4; ++i)
    {
        held += p.getVoices().voice(i).gate ? 1 : 0;
        used += p.getVoices().voice(i).note >= 0 ? 1 : 0;
    }
    REQUIRE(held <= 1); // une seule note de l'arp à la fois
    REQUIRE(used == 4); // mais chaque pas prend une nouvelle voix
    REQUIRE(p.getArpSeq().isRunning());
}

TEST_CASE("Patch bay : câbles appliqués en cours de lecture, sauvés et restaurés avec le state",
          "[processor][patch]")
{
    using gmz::In;
    using gmz::Jack;
    using gmz::Out;
    GrandmotherzProcessor a;
    a.setPlayConfigDetails(0, 2, 48000.0, 512);
    a.prepareToPlay(48000.0, 512);
    juce::MidiBuffer midi;
    playBlocks(a, midi, 1);

    // Depuis le message thread, pendant la lecture : appliqué au bloc suivant.
    REQUIRE(a.connect(Jack::of(Out::sampleHold), Jack::of(In::cutoff)));
    REQUIRE(a.connect(Jack::of(Out::lfoWave), Jack::mult(2)));
    REQUIRE(a.connect(Jack::of(Out::att), Jack::mult(2)));
    REQUIRE(a.connect(Jack::mult(2), Jack::of(In::vcaAmt)));
    REQUIRE_FALSE(a.connect(Jack::of(In::vca), Jack::of(In::cutoff)));
    REQUIRE(a.getEngine().patch().empty());
    playBlocks(a, midi, 1);
    REQUIRE(a.getEngine().patch() == a.getPatch());
    REQUIRE(a.getEngine().patch().isPatched(In::vcaAmt));

    juce::MemoryBlock block;
    a.getStateInformation(block);
    GrandmotherzProcessor b;
    b.setStateInformation(block.getData(), static_cast<int>(block.getSize()));
    REQUIRE(b.getPatch() == a.getPatch());
    b.setPlayConfigDetails(0, 2, 48000.0, 512);
    b.prepareToPlay(48000.0, 512);
    REQUIRE(b.getEngine().patch() == a.getPatch());

    // Un state sans câbles (projet d'avant la phase 7) recharge un patch vide.
    GrandmotherzProcessor old;
    old.getStateInformation(block); // pas de câble
    b.setStateInformation(block.getData(), static_cast<int>(block.getSize()));
    REQUIRE(b.getPatch().empty());
    b.unplug(In::cutoff);
    playBlocks(b, midi, 1);
    REQUIRE(b.getEngine().patch().empty());
}
