// Tests de la modulation (§3.3, §3.4, §10) : LFO, S/H, molettes MOD et PITCH, vélocité, POLY.
#include "DSP/Lfo.h"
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

// Période moyenne (s) entre débuts de cycle, sur `cycles` cycles.
double measurePeriod(dsp::Lfo& lfo, double hz, double rate, int cycles)
{
    long long first = -1, last = -1, n = 0;
    int count = 0;
    while (count <= cycles)
    {
        lfo.processSample(hz);
        if (lfo.cycleStarted())
        {
            if (first < 0)
                first = n;
            last = n;
            ++count;
        }
        ++n;
    }
    return static_cast<double>(last - first) / static_cast<double>(cycles) / rate;
}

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

// Patch de mesure : triangle 8′ seul, filtre ouvert, VCA en DRONE.
EngineParams measuringParams()
{
    EngineParams p;
    p.osc1Octave = 2;
    p.osc1Wave = 0;
    p.mixOsc2 = 0.0f;
    p.cutoffHz = 20000.0f;
    p.resonance = 0.0f;
    p.kbdTrack = 0;
    p.envAmt = 0.0f;
    p.vcaMode = 2;
    p.lfoCutoffAmt = 0.0f;
    return p;
}
} // namespace

TEST_CASE("LFO : RATE de 0,07 Hz à 1,3 kHz, loi exponentielle", "[mod][lfo]")
{
    REQUIRE(dsp::Lfo::rateForKnob(0.0f) == Approx(0.07f));
    REQUIRE(dsp::Lfo::rateForKnob(1.0f) == Approx(1300.0f));
    REQUIRE(dsp::Lfo::rateForKnob(0.5f) == Approx(std::sqrt(0.07f * 1300.0f)).epsilon(1e-4));

    // Bas de course : mesuré à 1 kHz d'échantillonnage pour aller vite (4 cycles ≈ 57 s).
    dsp::Lfo slow;
    slow.prepare(1000.0);
    REQUIRE(1.0 / measurePeriod(slow, dsp::Lfo::rateForKnob(0.0f), 1000.0, 4) == Approx(0.07).epsilon(1e-3));

    // Haut de course, à la fréquence suréchantillonnée.
    dsp::Lfo fast;
    fast.prepare(sr);
    REQUIRE(1.0 / measurePeriod(fast, dsp::Lfo::rateForKnob(1.0f), sr, 500) == Approx(1300.0).epsilon(1e-3));
}

TEST_CASE("LFO : formes, sens et niveau ±5 V", "[mod][lfo]")
{
    const double hz = 10.0;
    const auto period = static_cast<int>(sr / hz);
    const auto cycle = [&](dsp::LfoWave w)
    {
        dsp::Lfo lfo;
        lfo.prepare(sr);
        lfo.setWave(w);
        std::vector<float> v(static_cast<std::size_t>(period));
        for (auto& s : v)
            s = lfo.processSample(hz);
        return v;
    };
    const auto at = [&](const std::vector<float>& v, double frac)
    { return v[static_cast<std::size_t>(frac * period)]; };

    const auto sine = cycle(dsp::LfoWave::sine);
    REQUIRE(at(sine, 0.0) == Approx(0.0f).margin(0.01f));
    REQUIRE(at(sine, 0.25) == Approx(5.0f).margin(0.01f));
    REQUIRE(at(sine, 0.75) == Approx(-5.0f).margin(0.01f));

    const auto saw = cycle(dsp::LfoWave::saw); // descendante
    REQUIRE(at(saw, 0.1) == Approx(4.0f).margin(0.01f));
    REQUIRE(at(saw, 0.9) == Approx(-4.0f).margin(0.01f));

    const auto ramp = cycle(dsp::LfoWave::ramp); // montante
    REQUIRE(at(ramp, 0.1) == Approx(-4.0f).margin(0.01f));
    REQUIRE(at(ramp, 0.9) == Approx(4.0f).margin(0.01f));

    const auto square = cycle(dsp::LfoWave::square);
    REQUIRE(at(square, 0.25) == Approx(5.0f));
    REQUIRE(at(square, 0.75) == Approx(-5.0f));

    for (const auto* v : {&sine, &saw, &ramp, &square})
        for (float s : *v)
            REQUIRE(std::abs(s) <= 5.0f + 1e-4f);
}

TEST_CASE("LFO : monte en audio sans perdre sa justesse", "[mod][lfo]")
{
    for (auto w : {dsp::LfoWave::sine, dsp::LfoWave::square})
    {
        dsp::Lfo lfo;
        lfo.prepare(sr);
        lfo.setWave(w);
        std::vector<float> v(static_cast<std::size_t>(sr));
        for (auto& s : v)
            s = lfo.processSample(1300.0);
        REQUIRE(test::measureFrequency(v, sr) == Approx(1300.0).epsilon(1e-3));
    }
}

TEST_CASE("S/H : une nouvelle valeur par cycle, tenue entre deux", "[mod][sh]")
{
    dsp::Lfo lfo;
    lfo.prepare(sr);
    const double hz = 50.0;
    int changes = 0, starts = 0;
    float prev = lfo.sampleHold(), lo = 5.0f, hi = -5.0f;
    for (int n = 0; n < static_cast<int>(sr) + 100; ++n) // un peu plus de 1 s = 50 cycles
    {
        lfo.processSample(hz);
        const float s = lfo.sampleHold();
        if (s != prev)
        {
            ++changes;
            REQUIRE(lfo.cycleStarted()); // ne change qu'au début d'un cycle
        }
        starts += lfo.cycleStarted() ? 1 : 0;
        prev = s;
        lo = std::min(lo, s);
        hi = std::max(hi, s);
    }
    REQUIRE(starts == 50);
    REQUIRE(changes >= 49); // deux tirages identiques consécutifs : quasi impossible
    REQUIRE(changes <= starts);
    REQUIRE(lo >= -5.0f);
    REQUIRE(hi <= 5.0f);
    REQUIRE(hi - lo > 5.0f); // bien réparti sur ±5 V
}

TEST_CASE("LFO : SYNC IN remet la phase au début sur front montant", "[mod][lfo]")
{
    dsp::Lfo lfo;
    lfo.prepare(sr);
    for (int n = 0; n < 1000; ++n)
        lfo.processSample(3.0);
    REQUIRE(lfo.getPhase() > 0.01);
    const float before = lfo.sampleHold();
    lfo.processSample(3.0, 5.0f); // front montant
    REQUIRE(lfo.cycleStarted());
    REQUIRE(lfo.sampleHold() != before);
    REQUIRE(lfo.getPhase() < 2.0 * 3.0 / sr);
    for (int n = 0; n < 1000; ++n)
        lfo.processSample(3.0, 5.0f); // gate tenu : pas de nouveau reset
    REQUIRE(lfo.getPhase() > 0.01);
    lfo.processSample(3.0, 0.8f); // sous le seuil : pas de reset
    REQUIRE(lfo.getPhase() > 0.01);
}

TEST_CASE("Molette MOD à 0 : aucune modulation du LFO", "[mod][engine]")
{
    Engine e;
    e.prepare(sr);
    e.setSettings(measuring());
    auto p = measuringParams();
    p.lfoRateHz = 5.0f;
    p.lfoPitchAmt = 1.0f;
    p.lfoCutoffAmt = 1.0f;
    p.lfoPwAmt = 1.0f;
    p.cutoffHz = 1000.0f;
    e.setParams(p);
    e.setModWheel(0.0f);
    e.noteOn(57, 1.0f);
    for (int n = 0; n < 20000; ++n)
    {
        float s;
        e.render(&s, 1);
        REQUIRE(e.voice(0).osc1Volts() == Approx(e.voice(0).keyboardVolts()).margin(1e-6f));
        REQUIRE(e.voice(0).cutoffVolts() == Approx(dsp::hzToVolts(1000.0f)).margin(1e-4f));
    }

    // Molette à fond : PITCH AMT à fond = ±2 octaves (H15), CUTOFF AMT à fond = ±5 octaves (H16).
    e.setModWheel(1.0f);
    float pitchLo = 10.0f, pitchHi = -10.0f, cutLo = 10.0f, cutHi = -10.0f;
    for (int n = 0; n < static_cast<int>(0.5 * sr); ++n)
    {
        float s;
        e.render(&s, 1);
        const float d = e.voice(0).osc1Volts() - e.voice(0).keyboardVolts();
        pitchLo = std::min(pitchLo, d);
        pitchHi = std::max(pitchHi, d);
        cutLo = std::min(cutLo, e.voice(0).cutoffVolts());
        cutHi = std::max(cutHi, e.voice(0).cutoffVolts());
    }
    REQUIRE(pitchHi == Approx(2.0f).margin(0.01f));
    REQUIRE(pitchLo == Approx(-2.0f).margin(0.01f));
    REQUIRE(cutHi - cutLo == Approx(10.0f).margin(0.05f));
}

TEST_CASE("Molette PITCH : ±2 demi-tons exacts par défaut, plage réglable", "[mod][engine][pitch]")
{
    const auto measure = [](float wheel, float range)
    {
        Engine e;
        e.prepare(sr);
        auto s = measuring();
        s.pitchBendSemitones = range;
        e.setSettings(s);
        e.setParams(measuringParams());
        e.setPitchWheel(wheel);
        e.noteOn(57, 1.0f); // la 220 Hz
        const auto out = render(e, 1.0);
        return test::measureFrequency(out, sr, static_cast<std::size_t>(0.2 * sr));
    };
    REQUIRE(test::cents(measure(1.0f, 2.0f), 220.0) == Approx(200.0).margin(1.0));
    REQUIRE(test::cents(measure(-1.0f, 2.0f), 220.0) == Approx(-200.0).margin(1.0));
    REQUIRE(test::cents(measure(0.5f, 12.0f), 220.0) == Approx(600.0).margin(1.0));
    REQUIRE(test::cents(measure(1.0f, 0.0f), 220.0) == Approx(0.0).margin(1.0));
}

TEST_CASE("POLY : un seul LFO, modulation identique sur toutes les voix", "[mod][engine][poly]")
{
    Engine e;
    e.prepare(sr);
    e.setSettings(measuring());
    auto p = measuringParams();
    p.voiceMode = VoiceMode::poly;
    p.polyVoices = 4;
    p.lfoRateHz = 7.0f;
    p.lfoWave = 1;
    p.lfoPitchAmt = 0.5f;
    p.lfoCutoffAmt = 0.7f;
    p.cutoffHz = 800.0f;
    e.setParams(p);
    e.setModWheel(1.0f);
    e.setPitchWheel(0.3f);
    for (int n : {48, 55, 60, 64})
        e.noteOn(n, 0.8f);
    render(e, 0.01);
    e.noteOn(67, 0.8f); // note tardive : même phase de LFO que les autres
    for (int n = 0; n < 40000; ++n)
    {
        float s;
        e.render(&s, 1);
        const float ref = e.voice(0).osc1Volts() - e.voice(0).keyboardVolts();
        for (int i = 1; i < 4; ++i)
        {
            const auto& v = e.voice(i);
            REQUIRE(v.osc1Volts() - v.keyboardVolts() == Approx(ref).margin(1e-5f));
            REQUIRE(v.cutoffVolts() == Approx(e.voice(0).cutoffVolts()).margin(1e-5f));
        }
    }
}

TEST_CASE("Vélocité mémorisée par voix pour KB VEL OUT (non câblée)", "[mod][engine][velocity]")
{
    Engine e;
    e.prepare(sr);
    e.setSettings(measuring());
    auto p = measuringParams();
    p.voiceMode = VoiceMode::poly;
    p.polyVoices = 4;
    e.setParams(p);
    e.noteOn(48, 0.25f);
    e.noteOn(60, 1.0f);
    REQUIRE(e.kbVelOutVolts(0) == Approx(-2.5f));
    REQUIRE(e.kbVelOutVolts(1) == Approx(5.0f));

    auto s = measuring();
    s.kbVelUnipolar = true;
    e.setSettings(s);
    REQUIRE(e.kbVelOutVolts(0) == Approx(2.5f));
    REQUIRE(e.kbVelOutVolts(1) == Approx(10.0f));

    // La vélocité ne touche pas le son (comme l'original) : même rendu à vélocité 0,1 et 1.
    const auto play = [&](float vel)
    {
        Engine m;
        m.prepare(sr);
        m.setSettings(measuring());
        m.setParams(measuringParams());
        m.noteOn(57, vel);
        return render(m, 0.1);
    };
    REQUIRE(play(0.1f) == play(1.0f));
}
