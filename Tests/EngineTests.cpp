// Tests du moteur de voix : justesse 1 V/oct, patch init, KBD TRACK, POLY (§3, §3.5, §16 phase « Voix »).
#include "DSP/Pitch.h"
#include "Engine/Engine.h"
#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace gmz;
using Catch::Approx;

namespace
{
constexpr double sr = 192000.0;

// Réglages de mesure : pas de drift ni de pitch variance.
EngineSettings measuring()
{
    EngineSettings s;
    s.voice.drift = false;
    return s;
}

std::vector<float> render(Engine& e, double seconds)
{
    std::vector<float> out(static_cast<std::size_t>(seconds * sr));
    for (std::size_t i = 0; i < out.size(); i += 512)
        e.render(out.data() + i, static_cast<int>(std::min<std::size_t>(512, out.size() - i)));
    return out;
}

double midiHz(int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}
} // namespace

TEST_CASE("Moteur : 1 V/oct juste à ±3 cents sur 6 octaves", "[engine][pitch]")
{
    for (int note = 24; note <= 96; note += 12)
    {
        Engine e;
        e.prepare(sr);
        e.setSettings(measuring());
        EngineParams p;
        p.osc1Octave = 2; // 8′ : la note jouée
        p.osc1Wave = 0;   // triangle : passages à zéro nets
        p.mixOsc1 = 0.5f;
        p.mixOsc2 = 0.0f;
        p.cutoffHz = 20000.0f;
        p.resonance = 0.0f;
        p.kbdTrack = 0;
        p.envAmt = 0.0f;
        p.vcaMode = 2; // DRONE
        e.setParams(p);
        e.noteOn(note, 1.0f);
        const auto out = render(e, 1.2);
        const double f = test::measureFrequency(out, sr, static_cast<std::size_t>(0.2 * sr));
        INFO("note " << note << " : " << f << " Hz pour " << midiHz(note));
        REQUIRE(std::abs(test::cents(f, midiHz(note))) < 3.0);
    }
}

TEST_CASE("Moteur : octaves, FREQUENCY d'OSC 2 et FINE TUNE", "[engine][pitch]")
{
    const auto measure = [](const EngineParams& p)
    {
        Engine e;
        e.prepare(sr);
        e.setSettings(measuring());
        e.setParams(p);
        e.noteOn(57, 1.0f); // la 220 Hz
        const auto out = render(e, 1.0);
        return test::measureFrequency(out, sr, static_cast<std::size_t>(0.2 * sr));
    };
    EngineParams p;
    p.osc1Wave = 0;
    p.osc2Wave = 0;
    p.cutoffHz = 20000.0f;
    p.resonance = 0.0f;
    p.kbdTrack = 0;
    p.envAmt = 0.0f;
    p.vcaMode = 2;

    p.mixOsc1 = 0.5f; // OSC 1 seul, 32′ → 2 octaves sous la note
    p.mixOsc2 = 0.0f;
    p.osc1Octave = 0;
    REQUIRE(std::abs(test::cents(measure(p), 55.0)) < 3.0);
    p.fineTune = 1.0f; // +1 demi-ton (H13)
    REQUIRE(std::abs(test::cents(measure(p), 55.0 * std::pow(2.0, 1.0 / 12.0))) < 3.0);
    p.fineTune = 0.0f;

    p.mixOsc1 = 0.0f; // OSC 2 seul, 4′, FREQUENCY à fond = +7 demi-tons
    p.mixOsc2 = 0.5f;
    p.osc2Octave = 2;
    p.osc2Freq = 1.0f;
    REQUIRE(std::abs(test::cents(measure(p), 440.0 * std::pow(2.0, 7.0 / 12.0))) < 3.0);
}

TEST_CASE("Moteur : le patch init sonne sans câble et se tait au relâché", "[engine]")
{
    Engine e;
    e.prepare(sr);
    e.setSettings({});
    e.setParams({});
    REQUIRE(test::rms(render(e, 0.1)) == 0.0); // VCA en ENV : silence sans note

    e.noteOn(48, 0.8f);
    const auto held = render(e, 0.5);
    const double level = test::rms(held, held.size() / 2);
    INFO("RMS note tenue " << level << " V");
    REQUIRE(level > 0.25); // en volts, sortie du VCA (±5 V = pleine échelle)
    REQUIRE(level < 3.5);

    e.noteOff(48);
    render(e, 2.0);
    REQUIRE(test::rms(render(e, 0.1)) < 1.0e-4);
    REQUIRE(e.soundingVoices() == 0);
}

TEST_CASE("Moteur : auto-oscillation jouable en KBD TRACK 1:1", "[engine][ladder]")
{
    const auto selfOsc = [](int note)
    {
        Engine e;
        e.prepare(sr);
        e.setSettings(measuring());
        EngineParams p;
        p.mixOsc1 = p.mixOsc2 = 0.0f;
        p.cutoffHz = 261.6255653f; // do central : la coupure suit la note en 1:1
        p.resonance = 1.0f;
        p.kbdTrack = 2;
        p.envAmt = 0.0f;
        p.vcaMode = 2;
        e.setParams(p);
        e.noteOn(note, 1.0f);
        const auto out = render(e, 1.5);
        return test::measureFrequency(out, sr, static_cast<std::size_t>(0.7 * sr));
    };
    const double c4 = selfOsc(60), c5 = selfOsc(72), c3 = selfOsc(48);
    INFO("do3 " << c3 << " Hz, do4 " << c4 << " Hz, do5 " << c5 << " Hz");
    REQUIRE(std::abs(test::cents(c4, midiHz(60))) < 10.0);
    REQUIRE(std::abs(test::cents(c5 / c4, 2.0)) < 10.0);
    REQUIRE(std::abs(test::cents(c4 / c3, 2.0)) < 10.0);
}

TEST_CASE("Moteur : POLY fait sonner un accord, une voix par note", "[engine][poly]")
{
    Engine e;
    e.prepare(sr);
    e.setSettings({});
    EngineParams p;
    p.voiceMode = VoiceMode::poly;
    p.polyVoices = 6;
    p.release = 0.05f;
    e.setParams(p);
    for (int n : {48, 55, 60, 63})
        e.noteOn(n, 0.8f);
    const auto chord = render(e, 0.5);
    REQUIRE(e.soundingVoices() == 4);
    double peak = 0.0;
    for (float s : chord)
        peak = std::max(peak, static_cast<double>(std::abs(s)));
    INFO("crête de l'accord " << peak << " V");
    REQUIRE(peak * 0.7 / 5.0 < 1.0); // VOLUME par défaut, ±5 V → ±1 : sous 0 dBFS
    REQUIRE(test::rms(chord, chord.size() / 2) > 0.05);

    for (int n : {48, 55, 60, 63})
        e.noteOff(n);
    render(e, 1.0);
    REQUIRE(e.soundingVoices() == 0);
    for (int i = 0; i < 6; ++i)
        REQUIRE(e.allocator().voice(i).silent);
}

TEST_CASE("Moteur : MONO joue une seule voix et redescend sur la note tenue", "[engine][mono]")
{
    Engine e;
    e.prepare(sr);
    e.setSettings(measuring());
    EngineParams p;
    p.osc1Octave = 2;
    p.osc1Wave = 0;
    p.mixOsc2 = 0.0f;
    p.cutoffHz = 20000.0f;
    p.resonance = 0.0f;
    p.kbdTrack = 0;
    p.envAmt = 0.0f;
    e.setParams(p);
    e.noteOn(57, 1.0f);
    e.noteOn(69, 1.0f);
    render(e, 0.1);
    REQUIRE(e.soundingVoices() == 1);
    e.noteOff(69);
    const auto out = render(e, 1.0);
    REQUIRE(std::abs(test::cents(test::measureFrequency(out, sr, static_cast<std::size_t>(0.2 * sr)),
                                 220.0)) < 3.0);
}

TEST_CASE("Moteur : glide en MONO et Legato Glide", "[engine][glide]")
{
    const auto pitchAfter = [](bool legatoGlide, bool legato, double seconds)
    {
        Engine e;
        e.prepare(sr);
        e.setSettings(measuring());
        EngineParams p;
        p.glide = 0.8f; // ~0,9 s par octave en LCR
        p.legatoGlide = legatoGlide;
        e.setParams(p);
        e.noteOn(48, 1.0f);
        render(e, 0.05);
        if (!legato)
            e.noteOff(48);
        e.noteOn(60, 1.0f);
        render(e, seconds);
        return e.voice(0).keyboardVolts();
    };
    // Glide normal : à mi-chemin après une fraction du temps.
    REQUIRE(pitchAfter(false, false, 0.1) < -0.5f);
    // Legato Glide sans legato : saut direct.
    REQUIRE(pitchAfter(true, false, 0.01) == Approx(0.0f));
    // Legato Glide en legato : ça glisse.
    REQUIRE(pitchAfter(true, true, 0.1) < -0.5f);
}
