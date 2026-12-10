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
    REQUIRE(buffer.getMagnitude(0, 512) == 0.0f);

    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 100);
    float peak = 0.0f;
    for (int block = 0; block < 20; ++block)
    {
        p.processBlock(buffer, midi);
        midi.clear();
        peak = std::max(peak, buffer.getMagnitude(0, 512));
        REQUIRE(buffer.getMagnitude(1, 512) == buffer.getMagnitude(0, 512)); // mono dupliqué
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
