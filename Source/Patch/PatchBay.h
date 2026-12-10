#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <string_view>

// Patch bay (§13) : 21 entrées, 16 sorties, 4 mults. Topologie seulement (qui est relié à quoi) : petite,
// copiable telle quelle entre threads. Les tensions sont calculées par le moteur, échantillon par
// échantillon. Adapté de la PatchBay de DÉDALE (../labrys/plugins/dedale/Source/Patch/PatchBay.h) : une
// entrée = un câble, une sortie = plusieurs câbles, patcher une entrée casse sa normalisation ; en plus ici,
// les mults.
namespace gmz
{
enum class Out : std::uint8_t
{
    gate,       // GATE OUT (par voix)
    kb,         // KB OUT (par voix)
    kbVel,      // KB VEL OUT (par voix)
    lfoWave,    // WAVE OUT de la MODULATION
    sampleHold, // S/H OUT
    osc1Wave,   // par voix
    osc2Wave,   // par voix
    mixer,      // MIXER OUT (par voix)
    hpf,        // HPF OUT
    att,        // ATT OUT
    filter,     // FILTER OUT (par voix)
    envPos,     // +ENV OUT (par voix)
    envNeg,     // −ENV OUT (par voix)
    clock,      // CLOCK OUT de l'ARP / SEQ
    eurorack,   // EURORACK OUT (fréquence de base)
    reverb      // REVERB OUT (fréquence de base)
};
inline constexpr int numOutputs = 16;

enum class In : std::uint8_t
{
    lfoRate,   // RATE IN, sommé au knob (1 V/oct)
    lfoSync,   // SYNC IN
    osc1Pitch, // sommé au clavier
    osc1Pwm,   // PWM IN
    osc2Pitch, // sommé au clavier
    osc2LinFm, // LIN FM IN
    mixOsc1,   // normalisé sur OSC 1
    mixOsc2,   // normalisé sur OSC 2
    mixNoise,  // normalisé sur le bruit
    hpf,       // HPF IN
    att,       // ATT IN, normalisé sur +8 V
    filter,    // FILTER IN, normalisé sur la sortie du mixeur
    envAmt,    // ENV AMT IN, sommé au knob
    cutoff,    // CUTOFF IN, sommé
    trigger,   // TRIGGER IN, normalisé sur le GATE
    vcaAmt,    // VCA AMT IN
    vca,       // VCA IN, normalisé sur FILTER OUT
    reverb,    // REVERB IN, normalisé sur la sortie du VCA
    clock,     // CLOCK IN de l'ARP / SEQ
    onOff,     // ON/OFF IN
    reset      // RESET IN
};
inline constexpr int numInputs = 21;
inline constexpr int numMults = 4;
inline constexpr int multJacks = 4;

// Points par voix en POLY (§3.5) ; les autres sont globaux.
constexpr bool isPerVoice(Out o) noexcept
{
    switch (o)
    {
    case Out::gate:
    case Out::kb:
    case Out::kbVel:
    case Out::osc1Wave:
    case Out::osc2Wave:
    case Out::mixer:
    case Out::filter:
    case Out::envPos:
    case Out::envNeg:
        return true;
    default:
        return false;
    }
}

// Sorties audio : vues par un point global, les voix sont sommées (les CV prennent la dernière voix
// déclenchée).
constexpr bool isAudio(Out o) noexcept
{
    return o == Out::osc1Wave || o == Out::osc2Wave || o == Out::mixer || o == Out::filter;
}

constexpr bool isPerVoice(In i) noexcept
{
    return i >= In::osc1Pitch && i <= In::vca && i != In::hpf && i != In::att;
}

// Noms stables (state, presets) : snake_case, jamais renommés après la v1.
inline constexpr std::array<std::string_view, numOutputs> outputNames{
    "gate_out",      "kb_out",    "kb_vel_out",   "lfo_wave_out", "sh_out",     "osc1_wave_out",
    "osc2_wave_out", "mixer_out", "hpf_out",      "att_out",      "filter_out", "env_pos_out",
    "env_neg_out",   "clock_out", "eurorack_out", "reverb_out"};
inline constexpr std::array<std::string_view, numInputs> inputNames{
    "lfo_rate_in", "lfo_sync_in", "osc1_pitch_in", "osc1_pwm_in", "osc2_pitch_in", "osc2_lin_fm_in",
    "mix_osc1_in", "mix_osc2_in", "mix_noise_in",  "hpf_in",      "att_in",        "filter_in",
    "env_amt_in",  "cutoff_in",   "trigger_in",    "vca_amt_in",  "vca_in",        "reverb_in",
    "clock_in",    "on_off_in",   "reset_in"};
inline constexpr std::array<std::string_view, numMults> multNames{"mult_1", "mult_2", "mult_3", "mult_4"};

// Bout de câble : une sortie ou un mult côté départ, une entrée ou un mult côté arrivée.
struct Jack
{
    enum class Kind : std::uint8_t
    {
        output,
        input,
        mult
    };
    Kind kind = Kind::output;
    std::uint8_t index = 0;

    static constexpr Jack of(Out o) noexcept { return {Kind::output, static_cast<std::uint8_t>(o)}; }
    static constexpr Jack of(In i) noexcept { return {Kind::input, static_cast<std::uint8_t>(i)}; }
    static constexpr Jack mult(int m) noexcept { return {Kind::mult, static_cast<std::uint8_t>(m)}; }
    friend constexpr bool operator==(Jack, Jack) noexcept = default;
};

class PatchBay
{
public:
    // Ce qui alimente une entrée : rien, une sortie, ou un mult.
    static constexpr std::int8_t none = -1;
    static constexpr std::int8_t firstMult = numOutputs; // source >= firstMult : mult (source − firstMult)

    // Relie deux jacks. Départ : sortie ou mult ; arrivée : entrée ou mult. Un câble vers une entrée déjà
    // patchée remplace l'ancien. Faux si le câble est impossible (sens, mult vers mult, mult plein).
    bool connect(Jack from, Jack to) noexcept
    {
        if (from.kind == Jack::Kind::input || to.kind == Jack::Kind::output || !valid(from) || !valid(to))
            return false;
        if (from.kind == Jack::Kind::mult && to.kind == Jack::Kind::mult)
            return false;
        if (to.kind == Jack::Kind::mult)
        {
            const auto bit = static_cast<std::uint16_t>(1u << from.index);
            auto& sources = multSources[to.index];
            if ((sources & bit) != 0)
                return true;
            if (usedJacks(to.index) >= multJacks)
                return false;
            sources = static_cast<std::uint16_t>(sources | bit);
            return true;
        }
        const auto src = from.kind == Jack::Kind::mult ? static_cast<std::int8_t>(firstMult + from.index)
                                                       : static_cast<std::int8_t>(from.index);
        auto& current = inputSources[to.index];
        if (current == src)
            return true;
        if (from.kind == Jack::Kind::mult && usedJacks(from.index) >= multJacks)
            return false;
        current = src;
        return true;
    }

    // Retire le câble entre deux jacks (sans effet s'il n'existe pas).
    void disconnect(Jack from, Jack to) noexcept
    {
        if (!valid(from) || !valid(to))
            return;
        if (to.kind == Jack::Kind::mult && from.kind == Jack::Kind::output)
            multSources[to.index] = static_cast<std::uint16_t>(multSources[to.index] & ~(1u << from.index));
        else if (to.kind == Jack::Kind::input)
        {
            const auto src = from.kind == Jack::Kind::mult ? firstMult + from.index : from.index;
            if (inputSources[to.index] == src)
                inputSources[to.index] = none;
        }
    }

    // Débranche tout ce qui arrive sur une entrée.
    void unplug(In input) noexcept { inputSources[static_cast<std::size_t>(input)] = none; }
    void clear() noexcept
    {
        inputSources.fill(none);
        multSources.fill(0);
    }

    bool isPatched(In input) const noexcept { return source(input) != none; }
    std::int8_t source(In input) const noexcept { return inputSources[static_cast<std::size_t>(input)]; }
    std::uint16_t multInputs(int m) const noexcept { return multSources[static_cast<std::size_t>(m)]; }
    bool empty() const noexcept
    {
        for (auto s : inputSources)
            if (s != none)
                return false;
        return true; // un mult sans entrée reliée ne fait rien
    }

    // Jacks occupés d'un mult : sorties qui y entrent + entrées qui en sortent.
    int usedJacks(int m) const noexcept
    {
        int n = std::popcount(static_cast<unsigned>(multSources[static_cast<std::size_t>(m)]));
        for (auto s : inputSources)
            n += s == firstMult + m ? 1 : 0;
        return n;
    }

    friend bool operator==(const PatchBay&, const PatchBay&) noexcept = default;

private:
    static constexpr bool valid(Jack j) noexcept
    {
        switch (j.kind)
        {
        case Jack::Kind::output:
            return j.index < numOutputs;
        case Jack::Kind::input:
            return j.index < numInputs;
        case Jack::Kind::mult:
            return j.index < numMults;
        }
        return false;
    }

    std::array<std::int8_t, numInputs> inputSources{none, none, none, none, none, none, none,
                                                    none, none, none, none, none, none, none,
                                                    none, none, none, none, none, none, none};
    std::array<std::uint16_t, numMults> multSources{};
};

// Tensions des 16 sorties pour un échantillon.
using OutVolts = std::array<float, numOutputs>;

// Lecture des entrées dans un contexte : une voix (ses sorties par voix, les sorties globales) ou le global
// (sorties globales, et sorties par voix déjà réduites : somme pour l'audio, dernière voix pour une CV).
class JackReader
{
public:
    JackReader(const PatchBay& b, const OutVolts& own, const OutVolts& shared) noexcept
        : bay(&b), local(&own), global(&shared)
    {
    }

    bool patched(In input) const noexcept { return bay->isPatched(input); }

    // Tension vue par l'entrée : le câble (un mult somme ses sorties), sinon la normalisation.
    float read(In input, float normalled) const noexcept
    {
        const auto src = bay->source(input);
        if (src == PatchBay::none)
            return normalled;
        if (src < PatchBay::firstMult)
            return value(src);
        float sum = 0.0f;
        for (auto bits = static_cast<unsigned>(bay->multInputs(src - PatchBay::firstMult)); bits != 0;
             bits &= bits - 1)
            sum += value(std::countr_zero(bits));
        return sum;
    }

private:
    float value(int out) const noexcept
    {
        const auto o = static_cast<std::size_t>(out);
        return isPerVoice(static_cast<Out>(out)) ? (*local)[o] : (*global)[o];
    }

    const PatchBay* bay;
    const OutVolts* local;
    const OutVolts* global;
};

// Entrée gate / trigger avec hystérésis : haut au-dessus de `high`, bas sous `low`.
class GateDetector
{
public:
    // Vrai sur le front montant.
    bool process(float volts, float high, float low) noexcept
    {
        const bool was = state;
        if (volts > high)
            state = true;
        else if (volts < low)
            state = false;
        return state && !was;
    }
    bool isHigh() const noexcept { return state; }
    void reset() noexcept { state = false; }

private:
    bool state = false;
};
} // namespace gmz
