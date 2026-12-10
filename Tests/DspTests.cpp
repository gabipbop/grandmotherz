// Tests des modules DSP de la voix (§3.2, §4, §5, §6, §7, §11), isolément.
#include "DSP/Adsr.h"
#include "DSP/Glide.h"
#include "DSP/Ladder.h"
#include "DSP/Mixer.h"
#include "DSP/Utilities.h"
#include "DSP/Vco.h"
#include "TestHelpers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <numbers>

using namespace gmz;
using Catch::Approx;

namespace
{
constexpr double sr = 192000.0; // 48 kHz × 4

std::vector<float> renderVco(dsp::Wave wave, double hz, double seconds)
{
    dsp::Vco v;
    v.prepare(sr, 0.3);
    v.setWave(wave);
    std::vector<float> out(static_cast<std::size_t>(seconds * sr));
    for (auto& s : out)
        s = v.processSample(hz / sr, v.baseWidth());
    return out;
}
} // namespace

TEST_CASE("VCO : fréquence juste sur les 4 formes", "[dsp][vco]")
{
    for (auto wave : {dsp::Wave::triangle, dsp::Wave::saw, dsp::Wave::square, dsp::Wave::pulse})
        for (double hz : {55.0, 440.0, 3520.0})
        {
            const auto out = renderVco(wave, hz, 1.0);
            const double f = test::measureFrequency(out, sr, static_cast<std::size_t>(0.2 * sr));
            INFO("forme " << static_cast<int>(wave) << ", " << hz << " Hz, mesuré " << f);
            REQUIRE(std::abs(test::cents(f, hz)) < 0.5);
        }
}

TEST_CASE("VCO : sortie bornée et sans DC (couplage AC)", "[dsp][vco]")
{
    for (auto wave : {dsp::Wave::triangle, dsp::Wave::saw, dsp::Wave::square, dsp::Wave::pulse})
    {
        const auto out = renderVco(wave, 220.0, 2.0);
        double mean = 0.0, peak = 0.0;
        for (std::size_t i = out.size() / 2; i < out.size(); ++i)
        {
            mean += out[i];
            peak = std::max(peak, static_cast<double>(std::abs(out[i])));
        }
        mean /= static_cast<double>(out.size() / 2);
        INFO("forme " << static_cast<int>(wave));
        REQUIRE(std::abs(mean) < 0.01);
        REQUIRE(peak < 2.0); // l'impulsion étroite recentrée monte vers +1,8
    }
}

TEST_CASE("VCO : le PolyBLEP réduit le repliement de la dent de scie", "[dsp][vco]")
{
    // Dent de scie à 5 kHz : l'énergie de la différence entre deux échantillons consécutifs (proxy des
    // hautes fréquences) doit rester proche de celle d'une scie idéale et bien en dessous de la version
    // naïve.
    const double hz = 5000.0;
    const auto out = renderVco(dsp::Wave::saw, hz, 0.5);
    double hf = 0.0, naiveHf = 0.0, phase = 0.0, prev = -1.0;
    for (std::size_t i = 1000; i < out.size(); ++i)
    {
        hf += std::pow(out[i] - out[i - 1], 2.0);
        phase += hz / sr;
        phase -= std::floor(phase);
        const double naive = 2.0 * phase - 1.0;
        naiveHf += std::pow(naive - prev, 2.0);
        prev = naive;
    }
    REQUIRE(hf < 0.6 * naiveHf);
}

TEST_CASE("VCO : le sync dur verrouille OSC 2 sur la période d'OSC 1", "[dsp][vco][sync]")
{
    const int period = 400; // OSC 1 = 480 Hz à 192 kHz, période entière
    dsp::Vco o1, o2, free2;
    o1.prepare(sr, 0.0);
    o2.prepare(sr, 0.37);
    free2.prepare(sr, 0.37);
    o2.setWave(dsp::Wave::saw);
    free2.setWave(dsp::Wave::saw);
    const double f1 = sr / period, f2 = f1 * 2.37;
    std::vector<float> synced, unsynced;
    for (int i = 0; i < period * 40; ++i)
    {
        o1.processSample(f1 / sr);
        synced.push_back(o2.processSample(f2 / sr, 0.5f, o1.wrapTime()));
        unsynced.push_back(free2.processSample(f2 / sr));
    }
    // Comparaison d'une période à la suivante, une fois le couplage AC stabilisé.
    double errSync = 0.0, errFree = 0.0;
    for (std::size_t i = synced.size() - static_cast<std::size_t>(period) * 4; i + period < synced.size();
         ++i)
    {
        errSync = std::max(errSync, static_cast<double>(std::abs(synced[i] - synced[i + period])));
        errFree = std::max(errFree, static_cast<double>(std::abs(unsynced[i] - unsynced[i + period])));
    }
    REQUIRE(errSync < 0.01);
    REQUIRE(errFree > 0.5);
}

TEST_CASE("Ladder : auto-oscillation accordée sur la coupure", "[dsp][ladder]")
{
    for (float hz : {110.0f, 440.0f, 1760.0f})
    {
        dsp::Ladder l;
        l.prepare(sr);
        l.setResonance(1.0f);
        l.setCutoffHz(hz);
        l.kick();
        std::vector<float> out(static_cast<std::size_t>(1.5 * sr));
        for (auto& s : out)
            s = l.processSample(0.0f);
        const double f = test::measureFrequency(out, sr, static_cast<std::size_t>(0.5 * sr));
        INFO(hz << " Hz, mesuré " << f);
        REQUIRE(std::abs(test::cents(f, hz)) < 10.0);
        REQUIRE(test::rms(out, out.size() / 2) > 0.5); // amplitude utile (en volts)
    }
}

TEST_CASE("Ladder : pas d'auto-oscillation sous le seuil H12", "[dsp][ladder]")
{
    dsp::Ladder l;
    l.prepare(sr);
    l.setResonance(cal::selfOscTravel - 0.05f);
    l.setCutoffHz(440.0f);
    l.kick();
    std::vector<float> out(static_cast<std::size_t>(sr));
    for (auto& s : out)
        s = l.processSample(0.0f);
    REQUIRE(test::rms(out, out.size() / 2) < 1.0e-4);
}

TEST_CASE("Ladder : la résonance amincit les basses (perte mesurée)", "[dsp][ladder]")
{
    const auto gainAt50Hz = [](float resonance)
    {
        dsp::Ladder l;
        l.prepare(sr);
        l.setResonance(resonance);
        l.setCutoffHz(2000.0f);
        std::vector<float> in, out;
        for (int i = 0; i < static_cast<int>(sr); ++i)
        {
            const auto x = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * 50.0 * i / sr));
            in.push_back(x);
            out.push_back(l.processSample(x));
        }
        return 20.0 * std::log10(test::rms(out, out.size() / 2) / test::rms(in, in.size() / 2));
    };
    const double flat = gainAt50Hz(0.0f);
    const double resonant = gainAt50Hz(0.85f);
    const double expected = -20.0 * std::log10(1.0 + dsp::Ladder::feedbackFor(0.85f)); // gain DC 1/(1+k)
    INFO("0 % : " << flat << " dB, 85 % : " << resonant << " dB, attendu " << expected << " dB");
    REQUIRE(std::abs(flat) < 0.5);
    REQUIRE(resonant - flat == Approx(expected).margin(1.0));
}

TEST_CASE("Ladder : pente de 24 dB/oct au-dessus de la coupure", "[dsp][ladder]")
{
    const auto gainAt = [](double hz)
    {
        dsp::Ladder l;
        l.prepare(sr);
        l.setCutoffHz(500.0f);
        std::vector<float> out;
        for (int i = 0; i < static_cast<int>(sr / 2); ++i)
            out.push_back(
                l.processSample(static_cast<float>(0.05 * std::sin(2.0 * std::numbers::pi * hz * i / sr))));
        return 20.0 * std::log10(test::rms(out, out.size() / 2) / (0.05 / std::sqrt(2.0)));
    };
    const double slope = gainAt(8000.0) - gainAt(4000.0);
    INFO("pente mesurée " << slope << " dB/oct");
    REQUIRE(slope == Approx(-24.0).margin(1.5));
}

TEST_CASE("ADSR : loi des knobs calée sur les mesures (H6)", "[dsp][adsr]")
{
    REQUIRE(dsp::Adsr::secondsForKnob(0.0f) == Approx(0.002f));
    REQUIRE(dsp::Adsr::secondsForKnob(0.2f) == Approx(0.7f));
    REQUIRE(dsp::Adsr::secondsForKnob(0.5f) == Approx(2.2f));
    REQUIRE(dsp::Adsr::secondsForKnob(1.0f) == Approx(13.3f));
    REQUIRE(dsp::Adsr::secondsForKnob(0.1f) < 0.05f); // presque rien d'utile en bas de course
    for (float k : {0.0f, 0.05f, 0.3f, 0.7f, 1.0f})
        REQUIRE(dsp::Adsr::knobForSeconds(dsp::Adsr::secondsForKnob(k)) == Approx(k).margin(1.0e-4));
}

TEST_CASE("ADSR : temps d'attaque, de decay et de release", "[dsp][adsr]")
{
    for (float t : {0.01f, 0.1f, 1.0f})
    {
        dsp::Adsr e;
        e.prepare(sr);
        e.setParams(t, t, 1.0f, t); // sustain à 1 : le decay ne tire pas l'attaque vers le bas
        e.gateOn();
        int n = 0;
        while (e.processSample() < 0.99f && n < 20 * static_cast<int>(sr))
            ++n;
        INFO("attaque " << t << " s, mesuré " << n / sr);
        REQUIRE(n / sr == Approx(t).epsilon(0.08).margin(0.001));

        // Decay : 99 % de l'écart vers le sustain.
        e.setParams(t, t, 0.5f, t);
        n = 0;
        while (e.processSample() > 0.5f + 0.01f * 0.5f && n < 20 * static_cast<int>(sr))
            ++n;
        INFO("decay " << t << " s, mesuré " << n / sr);
        REQUIRE(n / sr == Approx(t).epsilon(0.08).margin(0.001));

        // Release : −40 dB.
        e.gateOff();
        n = 0;
        while (e.processSample() > 0.5f * 0.01f && n < 20 * static_cast<int>(sr))
            ++n;
        INFO("release " << t << " s, mesuré " << n / sr);
        REQUIRE(n / sr == Approx(t).epsilon(0.08).margin(0.001));
    }
}

TEST_CASE("ADSR : redéclenchement depuis le niveau courant, puis retour au repos", "[dsp][adsr]")
{
    dsp::Adsr e;
    e.prepare(sr);
    e.setParams(0.01f, 0.1f, 0.5f, 0.05f);
    e.gateOn();
    for (int i = 0; i < static_cast<int>(0.2 * sr); ++i)
        e.processSample();
    e.gateOn();
    const float after = e.processSample();
    REQUIRE(after == Approx(0.5f).margin(0.02f)); // pas de retour brutal à 0
    e.gateOff();
    for (int i = 0; i < static_cast<int>(sr); ++i)
        e.processSample();
    REQUIRE(e.isIdle());
}

TEST_CASE("Glide : LCR, LCT, EXP et Gated Glide", "[dsp][glide]")
{
    const auto samplesToReach = [](dsp::Glide& g, float target, float tolerance, bool held = true)
    {
        int n = 0;
        while (std::abs(g.processSample(held) - target) > tolerance && n < 10 * static_cast<int>(sr))
            ++n;
        return n / sr;
    };

    dsp::Glide g;
    g.prepare(sr);
    g.setTime(0.5f);

    g.setType(dsp::GlideType::lct); // temps constant quel que soit l'intervalle
    g.jumpTo(0.0f);
    g.glideTo(2.0f);
    REQUIRE(samplesToReach(g, 2.0f, 1.0e-5f) == Approx(0.5).epsilon(0.01));
    g.glideTo(1.5f);
    REQUIRE(samplesToReach(g, 1.5f, 1.0e-5f) == Approx(0.5).epsilon(0.01));

    g.setType(dsp::GlideType::lcr); // vitesse constante : 2 octaves = 2 × GLIDE
    g.jumpTo(0.0f);
    g.glideTo(2.0f);
    REQUIRE(samplesToReach(g, 2.0f, 1.0e-5f) == Approx(1.0).epsilon(0.01));

    g.setType(dsp::GlideType::exp); // 99 % de l'écart en GLIDE
    g.jumpTo(0.0f);
    g.glideTo(1.0f);
    REQUIRE(samplesToReach(g, 1.0f, 0.01f) == Approx(0.5).epsilon(0.02));

    // Gated Glide : sans touche tenue, la hauteur se fige (H2).
    g.setType(dsp::GlideType::lct);
    g.jumpTo(0.0f);
    g.glideTo(1.0f);
    for (int i = 0; i < 1000; ++i)
        g.processSample(true);
    const float frozen = g.value();
    for (int i = 0; i < 1000; ++i)
        g.processSample(false);
    REQUIRE(g.value() == frozen);

    REQUIRE(dsp::Glide::secondsForKnob(0.0f) == 0.0f);
    REQUIRE(dsp::Glide::secondsForKnob(1.0f) == Approx(cal::glideMaxSeconds));
}

TEST_CASE("Mixeur : linéaire jusqu'à 13 h, saturé au-delà", "[dsp][mixer]")
{
    // Un VCO seul à 0,5 (sous le coude) : gain linéaire 1 / 0,6.
    for (float x : {-5.0f, -2.0f, 1.0f, 4.0f})
        REQUIRE(dsp::Mixer::processSample(x, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f) ==
                Approx(x * 0.5f / 0.6f).margin(1.0e-4));
    // Deux VCO à fond : la sortie est comprimée, bornée.
    const float full = dsp::Mixer::processSample(5.0f, 5.0f, 0.0f, 1.0f, 1.0f, 0.0f);
    REQUIRE(full < 5.0f * (1.0f + cal::mixerSaturationSoftness) + 0.1f);
    REQUIRE(full < 0.6f * (2.0f * 5.0f / 0.6f)); // bien en dessous de la somme linéaire
    // Asymétrie : les deux alternances ne saturent pas pareil.
    REQUIRE(std::abs(dsp::Mixer::processSample(5.0f, 5.0f, 0, 1, 1, 0) +
                     dsp::Mixer::processSample(-5.0f, -5.0f, 0, 1, 1, 0)) > 0.01f);
}

TEST_CASE("Utilitaires : HIGH PASS à −3 dB sur sa coupure, ATTENUATOR normalisé à +8 V", "[dsp][utilities]")
{
    dsp::HighPass hp;
    hp.prepare(sr);
    hp.setCutoff(200.0f);
    std::vector<float> out;
    for (int i = 0; i < static_cast<int>(sr); ++i)
        out.push_back(
            hp.processSample(static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * i / sr))));
    REQUIRE(20.0 * std::log10(test::rms(out, out.size() / 2) * std::sqrt(2.0)) == Approx(-3.01).margin(0.1));
    REQUIRE(dsp::HighPass::cutoffForKnob(0.0f) == Approx(cal::hpfMinHz));
    REQUIRE(dsp::HighPass::cutoffForKnob(1.0f) == Approx(cal::hpfMaxHz));

    REQUIRE(dsp::Attenuator::processSample(0.0f) == 0.0f);
    REQUIRE(dsp::Attenuator::processSample(1.0f) == Approx(8.0f));
    REQUIRE(dsp::Attenuator::processSample(-0.5f) == Approx(-4.0f));
    REQUIRE(dsp::Attenuator::processSample(0.5f, 2.0f) == Approx(1.0f));
}
