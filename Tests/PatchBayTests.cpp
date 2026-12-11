// Tests de la patch bay (§13, §3.5) : topologie, normalisations, règles POLY, mults, feedback.
#include "Engine/Engine.h"
#include "Patch/PatchBay.h"
#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace gmz;
using Catch::Approx;

namespace
{
constexpr double sr = 192000.0;

Jack J(Out o)
{
    return Jack::of(o);
}
Jack J(In i)
{
    return Jack::of(i);
}

EngineSettings measuring()
{
    EngineSettings s;
    s.voice.drift = false;
    return s;
}

// Patch init sonore et stable : scie, filtre ouvert, DRONE, sans LFO.
EngineParams drone()
{
    EngineParams p;
    p.osc1Wave = 1;
    p.mixOsc1 = 0.5f;
    p.mixOsc2 = 0.5f;
    p.cutoffHz = 5000.0f;
    p.resonance = 0.0f;
    p.envAmt = 0.0f;
    p.lfoCutoffAmt = 0.0f;
    p.vcaMode = 2;
    return p;
}

std::vector<float> render(Engine& e, double seconds, std::vector<float>* reverbIn = nullptr)
{
    std::vector<float> out(static_cast<std::size_t>(seconds * sr));
    if (reverbIn != nullptr)
        reverbIn->assign(out.size(), 0.0f);
    for (std::size_t i = 0; i < out.size(); i += 256)
        e.render(out.data() + i, static_cast<int>(std::min<std::size_t>(256, out.size() - i)),
                 reverbIn != nullptr ? reverbIn->data() + i : nullptr);
    return out;
}

void settle(Engine& e, double seconds = 0.05)
{
    render(e, seconds);
}

Engine make(const EngineParams& p, const PatchBay& bay = {})
{
    Engine e;
    e.prepare(sr);
    e.setSettings(measuring());
    e.setParams(p);
    e.setPatch(bay);
    return e;
}
} // namespace

TEST_CASE("Patch bay : un câble par entrée, plusieurs par sortie, sens imposé", "[patch]")
{
    PatchBay bay;
    REQUIRE(bay.empty());
    REQUIRE(bay.connect(J(Out::lfoWave), J(In::cutoff)));
    REQUIRE(bay.connect(J(Out::lfoWave), J(In::osc1Pwm)));   // une sortie, deux câbles
    REQUIRE(bay.connect(J(Out::sampleHold), J(In::cutoff))); // remplace le câble de CUTOFF IN
    REQUIRE(bay.source(In::cutoff) == static_cast<int>(Out::sampleHold));
    REQUIRE(bay.source(In::osc1Pwm) == static_cast<int>(Out::lfoWave));

    REQUIRE_FALSE(bay.connect(J(In::cutoff), J(In::vca)));      // départ sur une entrée
    REQUIRE_FALSE(bay.connect(J(Out::lfoWave), J(Out::hpf)));   // arrivée sur une sortie
    REQUIRE_FALSE(bay.connect(Jack::mult(0), Jack::mult(1)));   // mult vers mult
    REQUIRE_FALSE(bay.connect(J(Out::lfoWave), Jack::mult(4))); // mult inexistant

    bay.disconnect(J(Out::lfoWave), J(In::cutoff)); // ce câble n'existe plus : sans effet
    REQUIRE(bay.isPatched(In::cutoff));
    bay.disconnect(J(Out::sampleHold), J(In::cutoff));
    REQUIRE_FALSE(bay.isPatched(In::cutoff));
    bay.unplug(In::osc1Pwm);
    REQUIRE(bay.empty());
}

TEST_CASE("Patch bay : un mult a 4 jacks", "[patch][mult]")
{
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::lfoWave), Jack::mult(0)));
    REQUIRE(bay.connect(J(Out::att), Jack::mult(0)));
    REQUIRE(bay.connect(Jack::mult(0), J(In::cutoff)));
    REQUIRE(bay.connect(Jack::mult(0), J(In::osc1Pitch)));
    REQUIRE(bay.usedJacks(0) == 4);
    REQUIRE_FALSE(bay.connect(Jack::mult(0), J(In::osc2Pitch)));
    REQUIRE_FALSE(bay.connect(J(Out::hpf), Jack::mult(0)));
    REQUIRE(bay.connect(J(Out::lfoWave), Jack::mult(0))); // déjà là : rien ne change
    bay.disconnect(J(Out::att), Jack::mult(0));
    REQUIRE(bay.connect(Jack::mult(0), J(In::osc2Pitch)));
}

TEST_CASE("Patch bay : chaque normalisation est cassée par un câble", "[patch][engine]")
{
    // ATT à 0 : une source à 0 V. La patcher dans l'entrée coupe le signal qui y arrivait.
    struct Case
    {
        In input;
        const char* name;
    };
    for (const auto& c :
         {Case{In::mixOsc1, "OSC 1 IN"}, Case{In::mixOsc2, "OSC 2 IN"}, Case{In::mixNoise, "NOISE IN"},
          Case{In::filter, "FILTER IN"}, Case{In::vca, "VCA IN"}})
    {
        INFO(c.name);
        auto p = drone();
        if (c.input == In::mixNoise)
        {
            p.mixOsc1 = p.mixOsc2 = 0.0f;
            p.mixNoise = 1.0f;
        }
        if (c.input == In::mixOsc2)
            p.mixOsc1 = 0.0f;
        if (c.input == In::mixOsc1)
            p.mixOsc2 = 0.0f;

        auto normal = make(p);
        normal.noteOn(48, 1.0f);
        REQUIRE(test::rms(render(normal, 0.2), 9600) > 0.3);

        PatchBay bay;
        REQUIRE(bay.connect(J(Out::att), J(c.input)));
        auto cut = make(p, bay);
        cut.noteOn(48, 1.0f);
        REQUIRE(test::rms(render(cut, 0.2), 9600) < 1.0e-4);
    }
}

TEST_CASE("Patch bay : TRIGGER IN remplace le GATE du clavier", "[patch][engine][env]")
{
    auto p = drone();
    p.vcaMode = 0; // ENV
    p.sustain = 1.0f;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::att), J(In::trigger)));

    // ATT à 0 (0 V) : la touche ne déclenche plus l'enveloppe.
    auto e = make(p, bay);
    e.noteOn(48, 1.0f);
    REQUIRE(test::rms(render(e, 0.2), 9600) < 1.0e-4);

    // ATT à fond (+8 V, > 1,2 V) sans aucune touche : l'enveloppe s'ouvre, la voix MONO joue.
    p.attenuator = 1.0f;
    auto open = make(p, bay);
    REQUIRE(test::rms(render(open, 0.2), 9600) > 0.3);
}

TEST_CASE("Patch bay : REVERB IN normalisé sur la sortie du VCA", "[patch][engine][reverb]")
{
    auto normal = make(drone());
    normal.noteOn(48, 1.0f);
    std::vector<float> rev;
    const auto out = render(normal, 0.1, &rev);
    REQUIRE(rev == out);

    PatchBay bay;
    REQUIRE(bay.connect(J(Out::lfoWave), J(In::reverb)));
    auto patched = make(drone(), bay);
    patched.noteOn(48, 1.0f);
    render(patched, 0.1, &rev);
    REQUIRE(rev.back() == Approx(patched.outputVolts(Out::lfoWave)));
}

TEST_CASE("ATTENUATOR : sans câble, source ±8 V réglable ; avec câble, atténue et inverse", "[patch][att]")
{
    for (float amount : {1.0f, 0.5f, 0.0f, -0.25f, -1.0f})
    {
        auto p = drone();
        p.attenuator = amount;
        auto e = make(p);
        settle(e);
        REQUIRE(e.outputVolts(Out::att) == Approx(8.0f * amount).margin(1.0e-4));
    }

    auto p = drone();
    p.attenuator = -0.5f;
    p.lfoRateHz = 3.0f;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::lfoWave), J(In::att)));
    auto e = make(p, bay);
    for (int i = 0; i < 20; ++i)
    {
        render(e, 0.013);
        // ATT lit le LFO du même échantillon (le LFO est calculé avant).
        REQUIRE(e.outputVolts(Out::att) == Approx(-0.5f * e.outputVolts(Out::lfoWave)).margin(1.0e-4));
    }
}

TEST_CASE("S/H OUT → CUTOFF IN : la coupure saute à chaque cycle du LFO", "[patch][engine][sh]")
{
    auto p = drone();
    p.kbdTrack = 0;
    p.lfoRateHz = 8.0f;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::sampleHold), J(In::cutoff)));
    auto e = make(p, bay);
    e.noteOn(60, 1.0f);
    settle(e, 0.1);
    const float knob = dsp::hzToVolts(5000.0f);
    float previous = 99.0f;
    int jumps = 0;
    for (int i = 0; i < 100; ++i)
    {
        render(e, 0.01); // 1 s en tout : 8 cycles
        const float sh = e.lfo().sampleHold();
        REQUIRE(e.voice(0).cutoffVolts() == Approx(knob + sh).margin(1.0e-3));
        jumps += sh != previous ? 1 : 0;
        previous = sh;
    }
    REQUIRE(jumps >= 7);
    REQUIRE(jumps <= 10);
}

TEST_CASE("MULT : les sorties entrantes sont sommées", "[patch][mult]")
{
    auto p = drone();
    p.kbdTrack = 0;
    p.attenuator = 0.25f; // +2 V
    p.lfoRateHz = 2.0f;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::lfoWave), Jack::mult(1)));
    REQUIRE(bay.connect(J(Out::att), Jack::mult(1)));
    REQUIRE(bay.connect(Jack::mult(1), J(In::cutoff)));
    REQUIRE(bay.connect(Jack::mult(1), J(In::hpf))); // une deuxième sortie du même mult
    auto e = make(p, bay);
    e.noteOn(60, 1.0f);
    const float knob = dsp::hzToVolts(5000.0f);
    for (int i = 0; i < 10; ++i)
    {
        render(e, 0.037);
        const float sum = e.outputVolts(Out::lfoWave) + e.outputVolts(Out::att);
        REQUIRE(e.voice(0).cutoffVolts() == Approx(knob + sum).margin(1.0e-3));
    }
}

TEST_CASE("POLY : un câble voix → voix est dupliqué dans chaque voix", "[patch][poly]")
{
    auto p = drone();
    p.voiceMode = VoiceMode::poly;
    p.polyVoices = 4;
    p.kbdTrack = 0;
    p.resonance = 0.3f;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::filter), J(In::osc2LinFm)));
    REQUIRE(bay.connect(J(Out::kb), J(In::cutoff)));

    // KB OUT → CUTOFF IN : chaque voix lit son propre clavier.
    auto chord = make(p, bay);
    chord.noteOn(48, 1.0f);
    chord.noteOn(60, 1.0f);
    settle(chord, 0.05);
    const float knob = dsp::hzToVolts(5000.0f);
    REQUIRE(chord.voice(0).cutoffVolts() == Approx(knob - 1.0f).margin(1.0e-3));
    REQUIRE(chord.voice(1).cutoffVolts() == Approx(knob).margin(1.0e-3));

    // FILTER OUT → LIN FM : la voix 0 sonne exactement pareil, seule ou avec une autre voix à côté.
    auto alone = make(p, bay);
    alone.noteOn(48, 1.0f);
    auto withOther = make(p, bay);
    withOther.noteOn(48, 1.0f);
    withOther.noteOn(55, 1.0f);
    auto unpatched = make(p);
    unpatched.noteOn(48, 1.0f);
    std::vector<float> scratch(64);
    double differsFromUnpatched = 0.0;
    for (int block = 0; block < 300; ++block)
    {
        alone.render(scratch.data(), 64);
        withOther.render(scratch.data(), 64);
        unpatched.render(scratch.data(), 64);
        REQUIRE(alone.voiceOutputVolts(0, Out::filter) == withOther.voiceOutputVolts(0, Out::filter));
        differsFromUnpatched = std::max(
            differsFromUnpatched, static_cast<double>(std::abs(alone.voiceOutputVolts(0, Out::filter) -
                                                               unpatched.voiceOutputVolts(0, Out::filter))));
    }
    REQUIRE(differsFromUnpatched > 0.1); // la FM agit bien
    REQUIRE(withOther.voiceOutputVolts(1, Out::filter) != withOther.voiceOutputVolts(0, Out::filter));
}

TEST_CASE("POLY : global → voix identique, voix → global sommé (audio) ou dernière voix (CV)",
          "[patch][poly]")
{
    auto p = drone();
    p.voiceMode = VoiceMode::poly;
    p.polyVoices = 4;
    p.kbdTrack = 0;
    p.lfoRateHz = 5.0f;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::lfoWave), J(In::cutoff))); // global → voix
    REQUIRE(bay.connect(J(Out::filter), J(In::hpf)));     // voix → global, audio
    REQUIRE(bay.connect(J(Out::kb), J(In::att)));         // voix → global, CV
    auto e = make(p, bay);
    e.noteOn(48, 1.0f);
    e.noteOn(55, 1.0f);
    e.noteOn(67, 1.0f); // dernière voix déclenchée : la 2
    std::vector<float> scratch(100);
    for (int i = 0; i < 20; ++i)
    {
        e.render(scratch.data(), 100);
        REQUIRE(e.voice(0).cutoffVolts() == Approx(e.voice(1).cutoffVolts()).margin(1.0e-5));
        REQUIRE(e.voice(2).cutoffVolts() == Approx(e.voice(1).cutoffVolts()).margin(1.0e-5));
        const float sum = (e.voiceOutputVolts(0, Out::filter) + e.voiceOutputVolts(1, Out::filter) +
                           e.voiceOutputVolts(2, Out::filter)) /
                          2.0f; // 1/√4
        REQUIRE(e.outputVolts(Out::filter) == Approx(sum).margin(1.0e-4));
        REQUIRE(e.outputVolts(Out::kb) == Approx(7.0f / 12.0f).margin(1.0e-4));
    }
}

TEST_CASE("KB VEL OUT → CUTOFF IN : la vélocité ouvre le filtre, l'accent prend le relais",
          "[patch][velocity]")
{
    auto p = drone();
    p.kbdTrack = 0;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::kbVel), J(In::cutoff)));
    const float knob = dsp::hzToVolts(5000.0f);

    auto e = make(p, bay);
    e.noteOn(60, 1.0f);
    settle(e);
    REQUIRE(e.voice(0).cutoffVolts() == Approx(knob + 5.0f).margin(1.0e-3));
    e.noteOn(62, 0.0f);
    settle(e);
    REQUIRE(e.voice(0).cutoffVolts() == Approx(knob - 5.0f).margin(1.0e-3));

    e.setAccent(true, 3.0f); // lecture du séquenceur : enveloppe d'accent
    settle(e);
    REQUIRE(e.voice(0).cutoffVolts() == Approx(knob + 3.0f).margin(1.0e-3));
}

TEST_CASE("+ENV OUT → RATE IN : l'enveloppe accélère le LFO (1 V/oct)", "[patch][mod][env]")
{
    auto p = drone();
    p.vcaMode = 0;
    p.attack = 0.0f;
    p.decay = 0.0f;
    p.sustain = 0.125f; // +1 V sur +ENV
    p.lfoRateHz = 100.0f;
    p.lfoWave = 0;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::envPos), J(In::lfoRate)));

    const auto lfoHz = [&](bool key)
    {
        auto e = make(p, bay);
        if (key)
            e.noteOn(60, 1.0f);
        settle(e, 0.2);
        std::vector<float> wave(static_cast<std::size_t>(0.5 * sr));
        std::vector<float> scratch(1);
        for (auto& v : wave)
        {
            e.render(scratch.data(), 1);
            v = e.outputVolts(Out::lfoWave);
        }
        return test::measureFrequency(wave, sr);
    };
    REQUIRE(lfoHz(false) == Approx(100.0).epsilon(0.01));
    REQUIRE(lfoHz(true) == Approx(200.0).epsilon(0.01));
}

TEST_CASE("Feedback : les boucles ne divergent pas", "[patch][feedback]")
{
    auto p = drone();
    p.mixOsc1 = 1.0f;
    p.mixOsc2 = 1.0f;
    p.resonance = 0.95f;
    p.attenuator = 1.0f;
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::filter), J(In::osc2LinFm)));
    REQUIRE(bay.connect(J(Out::mixer), J(In::mixOsc1))); // le mixeur dans lui-même
    REQUIRE(bay.connect(J(Out::hpf), J(In::hpf)));       // le HPF dans lui-même
    REQUIRE(bay.connect(J(Out::filter), Jack::mult(0)));
    REQUIRE(bay.connect(J(Out::hpf), Jack::mult(0)));
    REQUIRE(bay.connect(Jack::mult(0), J(In::filter))); // FILTER OUT + HPF → FILTER IN
    REQUIRE(bay.connect(J(Out::envPos), J(In::osc1Pitch)));
    REQUIRE(bay.connect(J(Out::att), J(In::att))); // ATT dans lui-même, à fond
    auto e = make(p, bay);
    e.noteOn(36, 1.0f);
    const auto out = render(e, 2.0);
    float peak = 0.0f;
    for (float v : out)
    {
        REQUIRE(std::isfinite(v));
        peak = std::max(peak, std::abs(v));
    }
    REQUIRE(peak < 20.0f);
    REQUIRE(std::isfinite(e.outputVolts(Out::att)));
}

TEST_CASE("LOCAL OFF : le clavier ne sort plus que par KB OUT et GATE OUT", "[patch][local]")
{
    auto p = drone();
    p.vcaMode = 0; // ENV
    p.sustain = 1.0f;
    auto s = measuring();
    s.local = false;

    Engine e;
    e.prepare(sr);
    e.setSettings(s);
    e.setParams(p);
    e.noteOn(72, 1.0f);
    REQUIRE(test::rms(render(e, 0.2), 9600) < 1.0e-4); // le GATE n'ouvre plus l'enveloppe
    REQUIRE(e.voiceOutputVolts(0, Out::kb) == Approx(1.0f));
    REQUIRE(e.voiceOutputVolts(0, Out::gate) == Approx(8.0f));

    // KB OUT → OSC 1 PITCH IN et GATE OUT → TRIGGER IN refont le chemin à la main : la note joue.
    PatchBay bay;
    REQUIRE(bay.connect(J(Out::kb), J(In::osc1Pitch)));
    REQUIRE(bay.connect(J(Out::gate), J(In::trigger)));
    p.mixOsc2 = 0.0f;
    p.osc1Octave = 2;
    p.osc1Wave = 0;
    p.cutoffHz = 20000.0f;
    e.setParams(p);
    e.setPatch(bay);
    e.noteOff(72);
    e.noteOn(69, 1.0f); // la 440
    const auto out = render(e, 0.5);
    REQUIRE(test::rms(out, 48000) > 0.3);
    REQUIRE(test::measureFrequency(out, sr, 48000) == Approx(440.0).epsilon(0.005));
}
