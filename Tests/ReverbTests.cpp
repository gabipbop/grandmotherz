// Tests de la reverb à ressort et de la chaîne de sortie (§8, §9) : stabilité, décroissance, MIX, dispersion,
// temps réel (aucune allocation pendant le traitement).
#include "Calibration.h"
#include "DSP/SpringReverb.h"
#include "DSP/Utilities.h"
#include "Engine/OutputStage.h"
#include "TestHelpers.h"

#include <atomic>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdlib>
#include <new>
#include <vector>

// Compteur d'allocations pour tout l'exécutable de tests : seules celles faites pendant `trapAllocations`
// sont comptées.
namespace
{
std::atomic<bool> trapAllocations{false};
std::atomic<int> trappedAllocations{0};
} // namespace

void* operator new(std::size_t size)
{
    if (trapAllocations.load(std::memory_order_relaxed))
        trappedAllocations.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t size)
{
    return operator new(size);
}
void operator delete(void* p) noexcept
{
    std::free(p);
}
void operator delete[](void* p) noexcept
{
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept
{
    std::free(p);
}
void operator delete[](void* p, std::size_t) noexcept
{
    std::free(p);
}

using namespace gmz;
using Catch::Approx;

namespace
{
constexpr double sr = 48000.0; // la reverb tourne à la fréquence de base

std::vector<float> wetResponse(dsp::SpringReverb& rv, const std::vector<float>& in, double seconds)
{
    std::vector<float> out(static_cast<std::size_t>(seconds * sr));
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = rv.processSample(i < in.size() ? in[i] : 0.0f);
    return out;
}

// Instant (s) du maximum de l'enveloppe d'une bande (passe-bande SVF), dans [0, upTo).
double bandArrival(const std::vector<float>& x, float hz, double upTo)
{
    dsp::Svf band;
    band.prepare(sr);
    band.setParams(hz, 4.0f);
    double best = 0.0, at = 0.0;
    const auto n = std::min(x.size(), static_cast<std::size_t>(upTo * sr));
    for (std::size_t i = 0; i < n; ++i)
    {
        const double e = std::abs(band.process(x[i]).bp);
        if (e > best)
        {
            best = e;
            at = static_cast<double>(i) / sr;
        }
    }
    return at;
}
} // namespace

TEST_CASE("Reverb : stable sur 60 s de bruit à ±5 V, puis se tait", "[reverb]")
{
    dsp::SpringReverb rv;
    rv.prepare(sr);
    dsp::Rng noise{123u};
    float peak = 0.0f;
    for (int n = 0; n < static_cast<int>(60.0 * sr); ++n)
    {
        const float y = rv.processSample(5.0f * noise.bipolar());
        REQUIRE(std::isfinite(y));
        peak = std::max(peak, std::abs(y));
    }
    INFO("crête du mouillé " << peak << " V");
    REQUIRE(peak < 20.0f);
    REQUIRE(peak > 0.5f);

    std::vector<float> tail(static_cast<std::size_t>(12.0 * sr));
    for (auto& s : tail)
        s = rv.processSample(0.0f);
    REQUIRE(test::rms(tail, tail.size() - static_cast<std::size_t>(sr)) < 1.0e-3);
}

TEST_CASE("Reverb : décroissance T60 ≈ 2,5 s ±20 % (H8)", "[reverb]")
{
    dsp::SpringReverb rv;
    rv.prepare(sr);
    dsp::Rng noise{7u};
    std::vector<float> burst(static_cast<std::size_t>(0.05 * sr));
    for (auto& s : burst)
        s = 4.0f * noise.bipolar();
    const auto out = wetResponse(rv, burst, 6.0);

    // Courbe de Schroeder (énergie restante), pente entre −5 et −25 dB extrapolée à −60 dB.
    std::vector<double> edc(out.size());
    double acc = 0.0;
    for (std::size_t i = out.size(); i-- > 0;)
    {
        acc += static_cast<double>(out[i]) * static_cast<double>(out[i]);
        edc[i] = acc;
    }
    const auto timeAt = [&](double db)
    {
        const double target = edc[0] * std::pow(10.0, db / 10.0);
        for (std::size_t i = 0; i < edc.size(); ++i)
            if (edc[i] <= target)
                return static_cast<double>(i) / sr;
        return -1.0;
    };
    const double t5 = timeAt(-5.0), t25 = timeAt(-25.0);
    REQUIRE(t5 > 0.0);
    REQUIRE(t25 > t5);
    const double t60 = 3.0 * (t25 - t5);
    INFO("T60 mesuré " << t60 << " s");
    REQUIRE(t60 == Approx(cal::springT60Seconds).epsilon(0.2));
}

TEST_CASE("Reverb : dispersion, les aigus du chirp grave arrivent après les graves", "[reverb]")
{
    dsp::SpringReverb rv;
    rv.prepare(sr);
    std::vector<float> impulse(1, 5.0f);
    const auto out = wetResponse(rv, impulse, 0.15);
    // Premier passage dans la cuve (avant le premier écho).
    const double window = 0.5 * cal::springDelaySecondsA + 0.04;
    const double low = bandArrival(out, 400.0f, window);
    const double high = bandArrival(out, 3000.0f, window);
    INFO("400 Hz à " << low * 1000.0 << " ms, 3 kHz à " << high * 1000.0 << " ms");
    REQUIRE(high - low > 0.004);
}

TEST_CASE("Sortie : MIX à 0 = signal sec exact, la cuve ne s'entend pas", "[reverb][output]")
{
    OutputStage a, b;
    for (auto* s : {&a, &b})
    {
        s->prepare(sr);
        s->setMix(0.0f);
        s->setVolume(0.7f);
    }
    b.shock(); // la cuve de b claque, mais MIX = 0
    dsp::OnePole dc;
    dc.prepare(sr);
    dc.setCutoff(cal::outputDcBlockHz);
    for (int n = 0; n < static_cast<int>(sr); ++n)
    {
        const float x = 3.0f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<float>(n) / 48000.0f);
        const auto fa = a.processSample(x);
        const auto fb = b.processSample(x);
        REQUIRE(fa.main == fb.main);
        REQUIRE(fa.eurorackOut == fb.eurorackOut);
        REQUIRE(fa.main ==
                Approx(dsp::softClip(dc.highpass(x) * 0.7f / cal::outputVolts, cal::outputClipKnee))
                    .margin(1e-6f));
    }
}

TEST_CASE("Sortie : MIX à 1 = mouillé seul, REVERB OUT toujours à 100 %", "[reverb][output]")
{
    OutputStage s;
    s.prepare(sr);
    s.setMix(1.0f);
    s.setVolume(1.0f);
    std::vector<float> main, rvOut;
    for (int n = 0; n < static_cast<int>(1.0 * sr); ++n)
    {
        const auto f = s.processSample(n == 0 ? 5.0f : 0.0f);
        main.push_back(f.main);
        rvOut.push_back(f.reverbOut);
    }
    // Le son direct (l'impulsion) n'apparaît pas : rien avant le trajet dans les ressorts.
    REQUIRE(test::rms(main, 0, static_cast<std::size_t>(0.01 * sr)) < 1.0e-4);
    REQUIRE(test::rms(main) > 1.0e-3);

    // MIX ne touche pas REVERB OUT.
    OutputStage dry;
    dry.prepare(sr);
    dry.setMix(0.0f);
    for (int n = 0; n < static_cast<int>(1.0 * sr); ++n)
        REQUIRE(dry.processSample(n == 0 ? 5.0f : 0.0f).reverbOut == rvOut[static_cast<std::size_t>(n)]);
}

TEST_CASE("Sortie : le choc fait claquer la cuve", "[reverb][output]")
{
    OutputStage s;
    s.prepare(sr);
    s.setMix(0.5f);
    std::vector<float> quiet, shocked;
    for (int n = 0; n < static_cast<int>(0.5 * sr); ++n)
        quiet.push_back(s.processSample(0.0f).reverbOut);
    s.shock();
    for (int n = 0; n < static_cast<int>(0.5 * sr); ++n)
        shocked.push_back(s.processSample(0.0f).reverbOut);
    REQUIRE(test::rms(quiet) == 0.0);
    REQUIRE(test::rms(shocked) > 0.05);
}

TEST_CASE("Reverb et sortie : aucune allocation pendant le traitement", "[reverb][output][realtime]")
{
    OutputStage s;
    s.prepare(sr);
    s.setMix(0.4f);
    dsp::Rng noise{9u};
    trappedAllocations = 0;
    trapAllocations = true;
    float sink = 0.0f;
    for (int n = 0; n < static_cast<int>(sr); ++n)
    {
        if (n == 1000)
            s.shock();
        sink += s.processSample(noise.bipolar()).main;
    }
    trapAllocations = false;
    REQUIRE(std::isfinite(sink));
    REQUIRE(trappedAllocations.load() == 0);
}
