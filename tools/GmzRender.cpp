// GmzRender : outils hors temps réel.
//   GmzRender --ui <dossier>             capture PNG du panneau (taille de base et ×2)
//   GmzRender --wav <dossier> [phase]    rendus WAV 48 kHz / 24 bits des scénarios d'écoute d'une phase
//                                        (toutes si absente ; docs/LISTENING_CHECKLIST.md)
//   GmzRender --presets <dossier>       rendu et mesure de chaque preset d'usine, démo des 8 meilleurs
//   GmzRender --bench                    charge CPU du processor complet (MONO et POLY 8 voix, ×4)
// Les rendus passent par le processor complet (paramètres APVTS, MIDI à l'échantillon, suréchantillonnage
// ×4).
#include "Parameters.h"
#include "PluginProcessor.h"
#include "Presets/PresetManager.h"

#include <functional>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <vector>

namespace
{
constexpr double rate = 48000.0;
constexpr int block = 256;

struct Note
{
    double on, off;
    int note;
};

struct Scenario
{
    int phase;
    const char* name;
    const char* description;
    double seconds;
    std::map<std::string, float> params; // valeurs fixes (unités du panneau)
    std::vector<Note> notes;
    std::function<void(double, std::map<std::string, float>&)>
        automation;                                        // valeurs qui bougent dans le temps
    std::vector<std::pair<gmz::Jack, gmz::Jack>> cables{}; // câbles de la patch bay
    double hostBpm = 0.0; // > 0 : transport de l'hôte en lecture à ce tempo (synchro de l'ARP / SEQ)
    gmz::ArpSeqSettings arpSettings{};
    int sequenceSlot = 0;
    std::string sequence{}; // séquence enregistrée au clavier avant le rendu (voir recordSequence)
};

// Transport simulé de l'hôte.
class RenderPlayHead final : public juce::AudioPlayHead
{
public:
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying(playing);
        info.setBpm(bpm);
        info.setPpqPosition(ppq);
        return info;
    }
};

void setParam(GrandmotherzProcessor& p, const std::string& id, float value)
{
    if (auto* param = p.getState().getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(value));
    else
        std::fprintf(stderr, "paramètre inconnu : %s\n", id.c_str());
}

float lerp(double t, double t0, double t1, float a, float b)
{
    const double x = std::clamp((t - t0) / (t1 - t0), 0.0, 1.0);
    return a + static_cast<float>(x) * (b - a);
}

std::vector<Scenario> scenarios()
{
    std::vector<Scenario> s;

    s.push_back({3,
                 "01_init",
                 "Patch init, sans câble : quatre notes graves puis médium.",
                 6.0,
                 {},
                 {{0.0, 0.8, 36}, {1.0, 1.8, 43}, {2.0, 2.8, 48}, {3.0, 4.6, 51}},
                 nullptr});

    s.push_back(
        {3,
         "02_resonance_sweep",
         "Do grave tenu, deux scies, RESONANCE de 0 à 100 % en 10 s : les basses s'amincissent puis le "
         "filtre auto-oscille (KBD TRACK 1:1).",
         12.0,
         {{"osc1_wave", 1},
          {"osc2_wave", 1},
          {"osc2_freq", 0.01f},
          {"cutoff", 700.0f},
          {"kbd_track", 2},
          {"env_amt", 0.0f},
          {"sustain", 1.0f},
          {"release", 0.5f}},
         {{0.0, 11.0, 36}},
         [](double t, auto& p) { p["resonance"] = lerp(t, 0.5, 10.5, 0.0f, 1.0f); }});

    s.push_back({3,
                 "03_mixer_drive",
                 "La grave tenu, scie + carré 16′, niveaux du mixeur de 0,2 à 1 en 8 s : propre, puis grogne "
                 "dès 13 h, puis overdrive en butée.",
                 10.0,
                 {{"osc1_wave", 1},
                  {"osc2_wave", 2},
                  {"osc2_octave", 0},
                  {"osc2_freq", 0.015f},
                  {"cutoff", 2500.0f},
                  {"resonance", 0.3f},
                  {"env_amt", 0.0f},
                  {"sustain", 1.0f}},
                 {{0.0, 9.5, 33}},
                 [](double t, auto& p)
                 {
                     p["mix_osc1"] = lerp(t, 0.5, 8.5, 0.2f, 1.0f);
                     p["mix_osc2"] = lerp(t, 0.5, 8.5, 0.2f, 1.0f);
                 }});

    s.push_back({3,
                 "04_sync_sweep",
                 "SYNC allumé, OSC 2 en scie seul, FREQUENCY de −1 à +1 en 8 s (0 → +24 demi-tons au-dessus "
                 "d'OSC 1) : balayage d'harmoniques typique du sync dur.",
                 10.0,
                 {{"osc_sync", 1},
                  {"osc2_wave", 1},
                  {"osc2_octave", 1},
                  {"osc1_octave", 2},
                  {"mix_osc1", 0.0f},
                  {"mix_osc2", 0.6f},
                  {"cutoff", 8000.0f},
                  {"resonance", 0.15f},
                  {"env_amt", 0.0f},
                  {"sustain", 1.0f}},
                 {{0.0, 9.5, 48}},
                 [](double t, auto& p) { p["osc2_freq"] = lerp(t, 0.5, 8.5, -1.0f, 1.0f); }});

    // Basse dub techno : 120 BPM, croches, legato glide sur les notes liées.
    std::vector<Note> dub;
    const double step = 0.25;
    struct Step
    {
        int note;
        double length; // en pas ; > 1 = lié à la suivante (glide)
    };
    const std::vector<Step> bar = {{29, 0.6}, {-1, 1}, {29, 0.6}, {41, 1.3},
                                   {29, 0.6}, {-1, 1}, {36, 1.3}, {34, 0.8}};
    for (int rep = 0; rep < 4; ++rep)
        for (std::size_t i = 0; i < bar.size(); ++i)
            if (bar[i].note >= 0)
            {
                const double on = (static_cast<double>(rep) * 8.0 + static_cast<double>(i)) * step;
                dub.push_back({on, on + bar[i].length * step, bar[i].note});
            }
    s.push_back(
        {3,
         "05_dub_bass",
         "Basse dub techno à 120 BPM : deux scies 16′ légèrement désaccordées, filtre bas et résonant, "
         "decay court, glide seulement sur les notes liées (Legato Glide).",
         8.5,
         {{"osc1_wave", 1},
          {"osc2_wave", 2},
          {"osc2_octave", 0},
          {"osc2_freq", 0.02f},
          {"mix_osc1", 0.55f},
          {"mix_osc2", 0.45f},
          {"cutoff", 160.0f},
          {"resonance", 0.55f},
          {"env_amt", 0.32f},
          {"attack", 0.002f},
          {"decay", 0.35f},
          {"sustain", 0.15f},
          {"release", 0.12f},
          {"glide", 0.55f},
          {"legato_glide", 1},
          {"kbd_track", 1}},
         dub,
         nullptr});

    s.push_back(
        {3,
         "06_poly_chord",
         "Mode POLY (6 voix) : accord de do mineur 9 puis la♭ maj7, attaques et releases lentes, drift "
         "indépendant par voix.",
         12.0,
         {{"voice_mode", 1},
          {"poly_voices", 6},
          {"osc1_octave", 2},
          {"osc1_wave", 1},
          {"osc2_octave", 1},
          {"osc2_wave", 1},
          {"osc2_freq", 0.012f},
          {"cutoff", 900.0f},
          {"resonance", 0.3f},
          {"env_amt", 0.25f},
          {"attack", 0.35f},
          {"decay", 1.5f},
          {"sustain", 0.7f},
          {"release", 1.6f}},
         {{0.0, 4.0, 48},
          {0.0, 4.0, 51},
          {0.0, 4.0, 55},
          {0.0, 4.0, 62},
          {5.0, 9.0, 44},
          {5.0, 9.0, 48},
          {5.0, 9.0, 51},
          {5.0, 9.0, 55}},
         nullptr});

    // --- Phase 4 : modulation -------------------------------------------------------------------------
    s.push_back({4,
                 "07_vibrato_wheel",
                 "Lead 8′ (scie + carré), LFO sinus à 5,5 Hz, PITCH AMT 0,25 : la molette MOD monte de 0 à 1 "
                 "en 4 s puis redescend, et un pitch bend de +2 demi-tons à 6 s.",
                 10.0,
                 {{"osc1_octave", 2},
                  {"osc1_wave", 1},
                  {"osc2_octave", 1},
                  {"osc2_wave", 2},
                  {"osc2_freq", 0.01f},
                  {"cutoff", 2200.0f},
                  {"resonance", 0.25f},
                  {"env_amt", 0.2f},
                  {"attack", 0.02f},
                  {"sustain", 0.8f},
                  {"release", 0.4f},
                  {"lfo_rate", 5.5f},
                  {"lfo_wave", 0},
                  {"lfo_pitch_amt", 0.25f},
                  {"lfo_cutoff_amt", 0.0f}},
                 {{0.0, 9.3, 64}},
                 [](double t, auto& p)
                 {
                     p["mod_wheel"] = t < 4.5 ? lerp(t, 0.5, 4.5, 0.0f, 1.0f) : lerp(t, 4.5, 5.5, 1.0f, 0.3f);
                     p["pitch_wheel"] = t < 6.0   ? 0.0f
                                        : t < 6.6 ? lerp(t, 6.0, 6.6, 0.0f, 1.0f)
                                        : t < 8.0 ? 1.0f
                                                  : lerp(t, 8.0, 8.3, 1.0f, 0.0f);
                 }});

    std::vector<Note> wobble;
    for (int b = 0; b < 4; ++b)
    {
        const double t0 = b * 2.0;
        const int root = b % 2 == 0 ? 29 : 27;
        wobble.push_back({t0, t0 + 1.9, root});
    }
    s.push_back(
        {4,
         "08_dub_wobble",
         "Basse dub à 120 BPM : deux scies 16′, filtre bas et résonant, LFO sinus en croches pointées "
         "(≈ 2,67 Hz) sur la coupure, MOD à fond. RATE passe à 8 Hz à 4 s (wobble en doubles croches).",
         8.5,
         {{"osc1_wave", 1},
          {"osc2_wave", 1},
          {"osc2_octave", 0},
          {"osc2_freq", 0.015f},
          {"cutoff", 180.0f},
          {"resonance", 0.6f},
          {"env_amt", 0.1f},
          {"attack", 0.003f},
          {"decay", 0.5f},
          {"sustain", 0.9f},
          {"release", 0.15f},
          {"kbd_track", 1},
          {"lfo_wave", 0},
          {"lfo_cutoff_amt", 0.55f},
          {"mod_wheel", 1.0f}},
         wobble,
         [](double t, auto& p) { p["lfo_rate"] = t < 4.0 ? 8.0f / 3.0f : 8.0f; }});

    s.push_back({4,
                 "09_slow_pwm",
                 "Carrés 8′ et 16′, PWM lente (LFO sinus à 0,4 Hz, PULSE WIDTH AMT 0,9, MOD à fond) : "
                 "le timbre s'ouvre et se referme comme un chorus, do grave tenu.",
                 10.0,
                 {{"osc1_octave", 2},
                  {"osc1_wave", 2},
                  {"osc2_octave", 0},
                  {"osc2_wave", 2},
                  {"osc2_freq", 0.006f},
                  {"cutoff", 3500.0f},
                  {"resonance", 0.1f},
                  {"env_amt", 0.0f},
                  {"attack", 0.2f},
                  {"sustain", 1.0f},
                  {"release", 0.8f},
                  {"lfo_rate", 0.4f},
                  {"lfo_wave", 0},
                  {"lfo_pw_amt", 0.9f},
                  {"lfo_cutoff_amt", 0.0f},
                  {"mod_wheel", 1.0f}},
                 {{0.0, 9.0, 48}},
                 nullptr});

    std::vector<Note> sh;
    for (int i = 0; i < 16; ++i)
        sh.push_back({i * 0.5, i * 0.5 + 0.45, i % 4 == 3 ? 43 : 36});
    Scenario shScenario{
        4,
        "10_sample_hold_cutoff",
        "Câble S/H OUT → CUTOFF IN (aperçu de la patch bay) : LFO à 8 Hz, la coupure saute à une "
        "valeur au hasard à chaque cycle, résonance haute, croches de basse sur do et sol.",
        8.5,
        {{"osc1_wave", 1},
         {"osc2_wave", 2},
         {"osc2_octave", 1},
         {"cutoff", 600.0f},
         {"resonance", 0.72f},
         {"env_amt", 0.0f},
         {"attack", 0.002f},
         {"decay", 0.3f},
         {"sustain", 0.7f},
         {"release", 0.08f},
         {"lfo_rate", 8.0f},
         {"lfo_cutoff_amt", 0.0f}},
        sh,
        nullptr};
    shScenario.cables = {{gmz::Jack::of(gmz::Out::sampleHold), gmz::Jack::of(gmz::In::cutoff)}};
    s.push_back(shScenario);

    s.push_back(
        {4,
         "11_audio_rate_fm",
         "LFO en audio sur la hauteur (façon FM) : sinus, OSC 1 en triangle seul, MOD à fond. RATE monte "
         "de 30 Hz à 1,3 kHz en 6 s, puis PITCH AMT de 0,15 à 0,6 sur RATE fixe à 220 Hz.",
         11.0,
         {{"osc1_octave", 2},
          {"osc1_wave", 0},
          {"mix_osc1", 0.6f},
          {"mix_osc2", 0.0f},
          {"cutoff", 9000.0f},
          {"resonance", 0.1f},
          {"env_amt", 0.0f},
          {"sustain", 1.0f},
          {"release", 0.3f},
          {"lfo_wave", 0},
          {"lfo_cutoff_amt", 0.0f},
          {"mod_wheel", 1.0f}},
         {{0.0, 10.5, 57}},
         [](double t, auto& p)
         {
             if (t < 6.5)
             {
                 p["lfo_rate"] = 30.0f * std::pow(1300.0f / 30.0f, lerp(t, 0.5, 6.5, 0.0f, 1.0f));
                 p["lfo_pitch_amt"] = 0.25f;
             }
             else
             {
                 p["lfo_rate"] = 220.0f;
                 p["lfo_pitch_amt"] = lerp(t, 6.5, 10.0, 0.15f, 0.6f);
             }
         }});

    // --- Phase 5 : reverb à ressort -------------------------------------------------------------------
    std::vector<Note> hits;
    for (int i = 0; i < 4; ++i)
        hits.push_back({0.25 + i * 1.0, 0.3 + i * 1.0, 60});
    for (int i = 0; i < 4; ++i)
        hits.push_back({4.25 + i * 1.0, 4.27 + i * 1.0, 72});
    s.push_back({5,
                 "12_spring_hits",
                 "Coups secs dans la cuve, MIX 0,4, VOLUME à fond : quatre « snares » de bruit (decay 120 "
                 "ms) puis quatre clics "
                 "très courts (impulsion, decay 5 ms) pour entendre le « boing » et les chirps.",
                 9.5,
                 {{"mix_osc1", 0.0f},
                  {"mix_osc2", 0.0f},
                  {"mix_noise", 1.0f},
                  {"cutoff", 12000.0f},
                  {"resonance", 0.1f},
                  {"env_amt", 0.0f},
                  {"attack", 0.002f},
                  {"decay", 0.12f},
                  {"sustain", 0.0f},
                  {"release", 0.08f},
                  {"volume", 1.0f},
                  {"reverb_mix", 0.4f}},
                 hits,
                 [](double t, auto& p)
                 {
                     const bool clicks = t >= 4.0;
                     p["mix_noise"] = clicks ? 0.0f : 1.0f;
                     p["mix_osc1"] = clicks ? 0.8f : 0.0f;
                     p["osc1_wave"] = 3;
                     p["cutoff"] = clicks ? 20000.0f : 12000.0f;
                     p["decay"] = clicks ? 0.005f : 0.12f;
                     p["release"] = clicks ? 0.005f : 0.08f;
                 }});

    auto dubReverb = s[4]; // 05_dub_bass, avec la cuve
    dubReverb.phase = 5;
    dubReverb.name = "13_dub_bass_reverb";
    dubReverb.description =
        "La basse dub de 05, MIX à 0,3 : la cuve épaissit et fait « boing » sur les attaques.";
    dubReverb.params["reverb_mix"] = 0.3f;
    s.push_back(dubReverb);

    auto chordReverb = s[5]; // 06_poly_chord, avec la cuve
    chordReverb.phase = 5;
    chordReverb.name = "14_poly_chord_reverb";
    chordReverb.description = "L'accord POLY de 06, MIX à 0,35.";
    chordReverb.params["reverb_mix"] = 0.35f;
    s.push_back(chordReverb);

    s.push_back(
        {5,
         "15_tank_shock",
         "Choc de la cuve (bouton) : deux chocs à vide (0,5 s et 3 s), puis un choc pendant une note grave "
         "tenue (6 s). MIX 0,5.",
         10.0,
         {{"osc1_wave", 1},
          {"osc2_wave", 2},
          {"osc2_octave", 0},
          {"cutoff", 400.0f},
          {"resonance", 0.3f},
          {"env_amt", 0.1f},
          {"sustain", 0.8f},
          {"release", 0.6f},
          {"reverb_mix", 0.5f}},
         {{5.0, 8.5, 31}},
         [](double t, auto& p)
         {
             const auto pulse = [t](double at) { return t >= at && t < at + 0.05; };
             p["reverb_shock"] = pulse(0.5) || pulse(3.0) || pulse(6.0) ? 1.0f : 0.0f;
         }});

    std::vector<Note> melody;
    const std::vector<std::pair<int, double>> line = {{67, 0.5}, {70, 0.5}, {72, 1.0}, {75, 0.5},
                                                      {74, 0.5}, {72, 1.0}, {70, 0.5}, {67, 1.5}};
    double at = 0.25;
    for (const auto& [note, len] : line)
    {
        melody.push_back({at, at + len * 0.8, note});
        at += len;
    }
    s.push_back({5,
                 "16_full_wet_melody",
                 "Mélodie de lead, MIX à fond (VOLUME 0,5) : seulement la cuve, sans le son direct.",
                 9.5,
                 {{"osc1_octave", 2},
                  {"osc1_wave", 1},
                  {"osc2_octave", 1},
                  {"osc2_wave", 0},
                  {"osc2_freq", 0.01f},
                  {"cutoff", 2500.0f},
                  {"resonance", 0.2f},
                  {"env_amt", 0.25f},
                  {"attack", 0.005f},
                  {"decay", 0.4f},
                  {"sustain", 0.6f},
                  {"release", 0.25f},
                  {"volume", 0.5f},
                  {"reverb_mix", 1.0f}},
                 melody,
                 nullptr});

    // --- Phase 6 : ARP / SEQ ------------------------------------------------------------------------
    // Position du knob RATE qui donne une division (en noires) quand l'horloge est externe.
    const auto rateFor = [](double quarters, bool triplet)
    {
        for (int i = 0; i <= 1000; ++i)
        {
            const float k = static_cast<float>(i) / 1000.0f;
            if (std::abs(gmz::ArpSeq::divisionForKnob(k, triplet) - quarters) < 1.0e-9)
                return k;
        }
        return 0.5f;
    };
    const std::map<std::string, float> pluck = {
        {"osc1_octave", 2},   {"osc1_wave", 1},   {"osc2_octave", 1},   {"osc2_wave", 2},
        {"osc2_freq", 0.01f}, {"cutoff", 900.0f}, {"resonance", 0.45f}, {"env_amt", 0.45f},
        {"attack", 0.002f},   {"decay", 0.18f},   {"sustain", 0.2f},    {"release", 0.12f},
        {"reverb_mix", 0.2f}};

    Scenario up{
        6,
        "17_arp_up_3oct_sync",
        "ARP montant sur 3 octaves, synchro sur le transport à 120 BPM en doubles croches : accord de do "
        "mineur 7 tenu.",
        8.5,
        pluck,
        {{0.0, 8.0, 48}, {0.0, 8.0, 51}, {0.0, 8.0, 55}, {0.0, 8.0, 58}},
        nullptr};
    up.hostBpm = 120.0;
    up.params["arp_play"] = 1;
    up.params["arp_oct_seq"] = 2;
    up.params["arp_rate"] = rateFor(0.25, false);
    s.push_back(up);

    Scenario random{
        6,
        "18_arp_random_hold",
        "ARP aléatoire avec HOLD, 2 octaves, doubles croches à 120 BPM : un accord joué puis lâché "
        "(le motif continue), nouvel accord à 4 s.",
        8.5,
        pluck,
        {{0.0, 0.3, 50},
         {0.05, 0.3, 57},
         {0.1, 0.3, 62},
         {4.0, 4.3, 53},
         {4.05, 4.3, 60},
         {4.1, 4.3, 65},
         {4.15, 4.3, 69}},
        nullptr};
    random.hostBpm = 120.0;
    random.params["arp_play"] = 1;
    random.params["arp_hold"] = 1;
    random.params["arp_direction"] = 2;
    random.params["arp_oct_seq"] = 1;
    random.params["arp_rate"] = rateFor(0.25, false);
    s.push_back(random);

    // Acid : 16 pas, ties, accents (câble KB VEL OUT → CUTOFF IN simulé) et legato glide.
    Scenario acid{
        6,
        "19_acid_seq",
        "Séquence acid de 16 pas à 128 BPM (doubles croches) : notes liées en legato avec glide, ties, "
        "silences et accents. Câble KB VEL OUT → CUTOFF IN simulé pour entendre les accents.",
        8.0,
        {{"osc1_octave", 1},
         {"osc1_wave", 1},
         {"mix_osc2", 0.0f},
         {"cutoff", 350.0f},
         {"resonance", 0.78f},
         {"env_amt", 0.35f},
         {"attack", 0.002f},
         {"decay", 0.2f},
         {"sustain", 0.0f},
         {"release", 0.05f},
         {"glide", 0.35f},
         {"legato_glide", 1},
         {"reverb_mix", 0.12f},
         {"arp_mode", 1},
         {"arp_play", 1}},
        {},
        nullptr};
    acid.hostBpm = 128.0;
    acid.params["arp_rate"] = rateFor(0.25, false);
    acid.sequence = "36 a 36 48 r 36~39 t 39 43 a 36 r 34 a 36~46 48 r 36 t 36 51 a 36";
    acid.cables = {{gmz::Jack::of(gmz::Out::kbVel), gmz::Jack::of(gmz::In::cutoff)}};
    s.push_back(acid);

    Scenario transposed{
        6,
        "20_seq_transposed",
        "Séquence de 8 pas (croches à 120 BPM), transposée par la note jouée : do, puis fa à 4 s, "
        "puis sol à 6 s (référence = première note de la séquence).",
        8.5,
        pluck,
        {{4.0, 4.2, 53}, {6.0, 6.2, 55}},
        nullptr};
    transposed.hostBpm = 120.0;
    transposed.params["arp_mode"] = 1;
    transposed.params["arp_play"] = 1;
    transposed.params["arp_rate"] = rateFor(0.5, false);
    transposed.sequence = "48 55 58 60 r 58 55 51";
    s.push_back(transposed);

    Scenario swing{
        6,
        "21_swing",
        "ARP en ordre de jeu, horloge interne à 150 pas/min, swing à 62 % : les pas impairs traînent.",
        8.0,
        pluck,
        {{0.0, 7.5, 48}, {0.0, 7.5, 55}, {0.0, 7.5, 60}, {0.0, 7.5, 63}},
        nullptr};
    swing.params["arp_play"] = 1;
    swing.params["arp_rate"] = (150.0f - 20.0f) / 260.0f;
    swing.arpSettings.swing = 0.62f;
    s.push_back(swing);

    // --- Phase 7 : patch bay ------------------------------------------------------------------------
    using gmz::In;
    using gmz::Jack;
    using gmz::Out;

    std::vector<Note> fmNotes;
    for (int i = 0; i < 4; ++i)
        fmNotes.push_back({i * 2.0, i * 2.0 + 1.7, i % 2 == 0 ? 36 : 43});
    Scenario fm{
        7,
        "22_filter_out_lin_fm",
        "FILTER OUT → LIN FM IN : OSC 2 modulé par la sortie du filtre (boucle de feedback). Résonance "
        "moyenne, la coupure monte de 200 Hz à 3 kHz sur chaque note : du grognement au métal.",
        8.5,
        {{"osc1_wave", 1},
         {"osc2_wave", 0},
         {"osc2_octave", 1},
         {"mix_osc1", 0.4f},
         {"mix_osc2", 0.6f},
         {"resonance", 0.45f},
         {"env_amt", 0.0f},
         {"attack", 0.005f},
         {"decay", 0.6f},
         {"sustain", 0.8f},
         {"release", 0.25f},
         {"lfo_cutoff_amt", 0.0f},
         {"reverb_mix", 0.12f}},
        fmNotes,
        [](double t, std::map<std::string, float>& p)
        {
            const double x = std::fmod(t, 2.0) / 1.7;
            p["cutoff"] = static_cast<float>(200.0 * std::pow(15.0, std::min(1.0, x)));
        }};
    fm.cables = {{Jack::of(Out::filter), Jack::of(In::osc2LinFm)}};
    s.push_back(fm);

    std::vector<Note> shNotes;
    for (int i = 0; i < 16; ++i)
        shNotes.push_back({i * 0.5, i * 0.5 + 0.45, i % 4 == 3 ? 43 : 36});
    Scenario sh7{7,
                 "23_sample_hold_cutoff",
                 "S/H OUT → CUTOFF IN par la vraie patch bay : LFO à 8 Hz, coupure au hasard à chaque cycle, "
                 "résonance haute, croches de basse. MOD à 0 : seul le câble module.",
                 8.5,
                 {{"osc1_wave", 1},
                  {"osc2_wave", 2},
                  {"osc2_octave", 1},
                  {"cutoff", 600.0f},
                  {"resonance", 0.72f},
                  {"env_amt", 0.0f},
                  {"attack", 0.002f},
                  {"decay", 0.3f},
                  {"sustain", 0.7f},
                  {"release", 0.08f},
                  {"lfo_rate", 8.0f},
                  {"lfo_cutoff_amt", 0.0f}},
                 shNotes,
                 nullptr};
    sh7.cables = {{Jack::of(Out::sampleHold), Jack::of(In::cutoff)}};
    s.push_back(sh7);

    Scenario dual{
        7,
        "24_two_filters_series",
        "Deux filtres en série : ladder → FILTER OUT → HPF IN, HPF OUT → VCA IN (passe-bande). Accord "
        "de basse tenu, scie + carré, le HIGH PASS monte de 40 Hz à 2 kHz puis redescend.",
        8.5,
        {{"osc1_wave", 1},
         {"osc2_wave", 2},
         {"osc2_octave", 1},
         {"osc2_freq", 0.01f},
         {"cutoff", 2500.0f},
         {"resonance", 0.35f},
         {"env_amt", 0.0f},
         {"attack", 0.01f},
         {"sustain", 1.0f},
         {"release", 0.4f},
         {"lfo_cutoff_amt", 0.0f},
         {"reverb_mix", 0.15f}},
        {{0.0, 8.0, 36}},
        [](double t, std::map<std::string, float>& p)
        {
            const double x = t < 4.0 ? t / 4.0 : std::max(0.0, (8.0 - t) / 4.0);
            p["hpf_cutoff"] = static_cast<float>(40.0 * std::pow(50.0, x));
        }};
    dual.cables = {{Jack::of(Out::filter), Jack::of(In::hpf)}, {Jack::of(Out::hpf), Jack::of(In::vca)}};
    s.push_back(dual);

    Scenario accent{
        7,
        "25_acid_accent_cutoff",
        "La séquence acid de la phase 6 avec le vrai câble KB VEL OUT → CUTOFF IN : les accents du "
        "séquenceur (enveloppe rapide) ouvrent le filtre.",
        8.0,
        acid.params,
        {},
        nullptr};
    accent.hostBpm = acid.hostBpm;
    accent.sequence = acid.sequence;
    accent.cables = {{Jack::of(Out::kbVel), Jack::of(In::cutoff)}};
    s.push_back(accent);

    Scenario am{7,
                "26_am_lfo_vca",
                "AM : LFO WAVE OUT (sinus) → VCA AMT IN, en DRONE avec une note tenue. RATE monte de 3 Hz "
                "(trémolo) à 220 Hz (bandes latérales, son de cloche).",
                8.5,
                {{"osc1_wave", 1},
                 {"osc1_octave", 2},
                 {"mix_osc2", 0.0f},
                 {"cutoff", 4000.0f},
                 {"resonance", 0.1f},
                 {"env_amt", 0.0f},
                 {"vca_mode", 2},
                 {"lfo_wave", 0},
                 {"lfo_cutoff_amt", 0.0f},
                 {"reverb_mix", 0.15f}},
                {{0.0, 8.0, 57}},
                [](double t, std::map<std::string, float>& p)
                {
                    p["lfo_rate"] = static_cast<float>(
                        3.0 * std::pow(220.0 / 3.0, std::clamp((t - 0.5) / 7.0, 0.0, 1.0)));
                }};
    am.cables = {{Jack::of(Out::lfoWave), Jack::of(In::vcaAmt)}};
    s.push_back(am);
    return s;
}

// Charge CPU du processor complet (×4, reverb comprise), en % d'un cœur : temps de calcul / durée audio.
int bench()
{
    const auto run = [](bool poly)
    {
        GrandmotherzProcessor p;
        p.setPlayConfigDetails(0, 2, rate, block);
        if (poly)
        {
            setParam(p, "voice_mode", 1);
            setParam(p, "poly_voices", 8);
        }
        setParam(p, "reverb_mix", 0.3f);
        setParam(p, "mod_wheel", 0.5f);
        p.prepareToPlay(rate, block);
        juce::AudioBuffer<float> buf(2, block);
        juce::MidiBuffer midi;
        for (int i = 0; i < (poly ? 8 : 1); ++i)
            midi.addEvent(juce::MidiMessage::noteOn(1, 48 + 3 * i, 0.8f), 0);
        const double seconds = 20.0;
        const int blocks = static_cast<int>(seconds * rate / block);
        const auto t0 = juce::Time::getHighResolutionTicks();
        for (int b = 0; b < blocks; ++b)
        {
            p.processBlock(buf, midi);
            midi.clear();
        }
        const double elapsed =
            juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - t0);
        std::printf("%-22s %5.2f %% d'un cœur (%.0f s d'audio en %.2f s)\n",
                    poly ? "POLY 8 voix, ×4" : "MONO, ×4", 100.0 * elapsed / seconds, seconds, elapsed);
    };
    run(false);
    run(true);
    return 0;
}

// Enregistre une séquence comme au clavier, en mode REC, un geste par bloc (le son est jeté ensuite).
// Jetons séparés par des espaces : un numéro de note MIDI, « r » (REST), « t » (TIE, avant la note qui suit),
// « a » (ACCENT sur la note précédente), « 48~51 » (51 joué pendant que 48 est tenu : legato).
void recordSequence(GrandmotherzProcessor& p, int slot, const std::string& text)
{
    setParam(p, "arp_play", 0.0f);
    setParam(p, "arp_mode", 2.0f);
    setParam(p, "arp_oct_seq", static_cast<float>(slot));
    juce::AudioBuffer<float> buf(2, block);
    const auto run = [&](juce::MidiBuffer& midi)
    {
        p.processBlock(buf, midi);
        midi.clear();
    };
    juce::MidiBuffer midi;
    run(midi);
    for (const auto& token : juce::StringArray::fromTokens(juce::String(text), " ", ""))
    {
        if (token == "r" || token == "t" || token == "a")
        {
            const char* id = token == "r" ? "arp_rest" : (token == "t" ? "arp_tie" : "arp_accent");
            setParam(p, id, 1.0f);
            run(midi);
            setParam(p, id, 0.0f);
            run(midi);
            continue;
        }
        const auto first = token.upToFirstOccurrenceOf("~", false, false).getIntValue();
        midi.addEvent(juce::MidiMessage::noteOn(1, first, 0.8f), 0);
        if (token.containsChar('~'))
        {
            const auto second = token.fromFirstOccurrenceOf("~", false, false).getIntValue();
            midi.addEvent(juce::MidiMessage::noteOn(1, second, 0.8f), 10);
            midi.addEvent(juce::MidiMessage::noteOff(1, first), 20);
            midi.addEvent(juce::MidiMessage::noteOff(1, second), 30);
        }
        else
        {
            midi.addEvent(juce::MidiMessage::noteOff(1, first), 20);
        }
        run(midi);
    }
}

bool writeWav(const juce::File& file, const juce::AudioBuffer<float>& audio)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor(
        stream,
        juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
}

// Phrase d'écoute selon la catégorie du preset (temps en secondes, notes MIDI).
std::vector<Note> phraseFor(const std::string& category)
{
    std::vector<Note> n;
    if (category == "Bass" || category == "Patch")
    {
        const int riff[] = {36, 36, 48, 36, 43, 36, 46, 41};
        for (int bar = 0; bar < 2; ++bar)
            for (int i = 0; i < 8; ++i)
            {
                const double t = bar * 2.0 + i * 0.25;
                n.push_back({t, t + 0.2, riff[i]});
            }
        n.push_back({4.0, 5.5, 36});
    }
    else if (category == "Lead" || category == "Init")
    {
        const int melody[] = {60, 62, 63, 67, 65, 63, 62, 67, 72, 70, 67, 63};
        for (int i = 0; i < 12; ++i)
            n.push_back({i * 0.4, i * 0.4 + 0.45, melody[i]}); // légèrement liées : legato / glide
        n.push_back({4.8, 6.0, 60});
    }
    else if (category == "Poly")
    {
        const std::vector<std::vector<int>> chords{
            {48, 51, 55, 58}, {53, 56, 60, 63}, {51, 55, 58, 62}, {46, 50, 53, 57}};
        for (int i = 0; i < 4; ++i)
            for (int note : chords[static_cast<std::size_t>(i)])
                n.push_back({i * 1.4, i * 1.4 + 1.0, note});
    }
    else if (category == "Drone")
    {
        n.push_back({0.0, 6.0, 36});
    }
    else if (category == "Slow") // notes longues qui se répondent
    {
        n.push_back({0.0, 2.8, 48});
        n.push_back({3.0, 6.0, 43});
    }
    else if (category == "Arp") // l'arpège tourne sur l'accord tenu
    {
        for (int note : {48, 51, 55})
            n.push_back({0.0, 6.0, note});
    }
    // Séquences : la séquence joue seule (PLAY), une touche la transpose à mi-chemin.
    else if (category == "Sequence")
    {
        n.push_back({3.0, 3.2, 41});
    }
    return n;
}

// Rend chaque preset d'usine, mesure crête et RMS, puis assemble la démo des 8 presets les plus forts.
// Les feuilles de patch n'ont pas de catégorie musicale : phrase d'écoute choisie par preset.
std::string listeningStyle(const gmz::FactoryPreset& preset)
{
    if (preset.category != "Patch Sheets")
        return preset.category;
    if (!preset.sequence.empty())
        return "Sequence";
    static const std::map<std::string, std::string> styles{
        {"Disco Tom", "Bass"}, {"Fat Pluck Bass", "Bass"}, {"Wrecked Bass", "Bass"}, {"Drone Tides", "Drone"},
        {"The Dream", "Slow"}, {"Cosmochordal", "Slow"},   {"Evolution Arp", "Arp"}, {"Disco-Drone", "Arp"}};
    const auto it = styles.find(preset.name);
    return it != styles.end() ? it->second : "Lead";
}

bool writeDemo(const juce::File& file, const std::map<std::string, juce::AudioBuffer<float>>& rendered,
               const std::vector<std::string>& names)
{
    // 5,5 s par preset, fondu de 0,3 s, 0,4 s de silence entre deux.
    const int part = static_cast<int>(5.5 * rate), gap = static_cast<int>(0.4 * rate),
              fade = static_cast<int>(0.3 * rate);
    juce::AudioBuffer<float> demo(2, static_cast<int>(names.size()) * (part + gap));
    demo.clear();
    int at = 0;
    for (const auto& name : names)
    {
        const auto& src = rendered.at(name);
        for (int ch = 0; ch < 2; ++ch)
        {
            demo.copyFrom(ch, at, src, ch, 0, part);
            demo.applyGainRamp(ch, at + part - fade, fade, 1.0f, 0.0f);
        }
        std::printf("démo %5.1f s : %s\n", at / rate, name.c_str());
        at += part + gap;
    }
    std::printf("%s\n", file.getFullPathName().toRawUTF8());
    return writeWav(file, demo);
}

int renderPresets(const juce::File& dir)
{
    const auto all = dir.getChildFile("tous");
    all.createDirectory();
    const auto sheets = dir.getChildFile("patchsheets");
    sheets.createDirectory();
    constexpr double seconds = 6.5;
    const int total = static_cast<int>(seconds * rate);
    std::map<std::string, juce::AudioBuffer<float>> rendered;
    int problems = 0;
    juce::String report;
    for (std::size_t i = 0; i < gmz::factoryPresets().size(); ++i)
    {
        const auto& preset = gmz::factoryPresets()[i];
        GrandmotherzProcessor p;
        p.setPlayConfigDetails(0, 2, rate, block);
        RenderPlayHead head;
        head.bpm = 124.0;
        p.setPlayHead(&head);
        p.prepareToPlay(rate, block);
        p.getPresets().loadFactory(static_cast<int>(i));
        const auto style = listeningStyle(preset);
        const bool sequence = style == "Sequence" || style == "Arp";
        if (sequence)
            setParam(p, "arp_play", 1.0f);
        p.prepareToPlay(rate, block); // repart du silence

        const auto notes = phraseFor(style);
        juce::AudioBuffer<float> out(2, total);
        juce::AudioBuffer<float> buf(2, block);
        for (int start = 0; start < total; start += block)
        {
            const int len = std::min(block, total - start);
            juce::MidiBuffer midi;
            for (const auto& n : notes)
            {
                const int on = static_cast<int>(n.on * rate), off = static_cast<int>(n.off * rate);
                if (on >= start && on < start + len)
                    midi.addEvent(juce::MidiMessage::noteOn(1, n.note, 0.8f), on - start);
                if (off >= start && off < start + len)
                    midi.addEvent(juce::MidiMessage::noteOff(1, n.note), off - start);
            }
            head.playing = sequence;
            head.ppq = start / rate * head.bpm / 60.0;
            buf.setSize(2, len, false, false, true);
            p.processBlock(buf, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom(ch, start, buf, ch, 0, len);
        }

        const auto name = juce::String(i < 10 ? "0" : "") + juce::String(static_cast<int>(i)) + "_" +
                          juce::String(preset.name).replaceCharacter(' ', '_');
        const auto folder = preset.category == "Patch Sheets" ? sheets : all;
        if (!writeWav(folder.getChildFile(name + ".wav"), out))
            return 3;
        const float peak = out.getMagnitude(0, 0, total);
        const float rmsLevel = out.getRMSLevel(0, 0, total);
        const double peakDb = juce::Decibels::gainToDecibels(peak),
                     rmsDb = juce::Decibels::gainToDecibels(rmsLevel);
        // Clip : crête au-delà de −1 dBFS (coude de l'écrêtage doux) ; silence : RMS sous −40 dBFS.
        const bool clip = peakDb > -1.0, silent = rmsDb < -40.0;
        problems += clip || silent ? 1 : 0;
        char text[160];
        std::snprintf(text, sizeof(text), "%-18s %-12s crête %6.1f dBFS  RMS %6.1f dBFS  %s",
                      preset.name.c_str(), preset.category.c_str(), peakDb, rmsDb,
                      clip ? "CLIP" : (silent ? "SILENCE" : "ok"));
        const auto line = juce::String::fromUTF8(text);
        std::printf("%s\n", line.toRawUTF8());
        report << line << "\n";
        rendered.emplace(preset.name, std::move(out));
    }
    dir.getChildFile("mesures.txt").replaceWithText(report);

    // Démos, choisies à l'écoute des mesures et des rendus.
    if (!writeDemo(dir.getChildFile("demo_8_presets.wav"), rendered,
                   {"Acid Line", "Dub Chord Stab", "Deep Pluck", "Growl FM", "Sync Lead", "Warm Pad",
                    "Rust Drone", "Mult Bridge"}) ||
        !writeDemo(sheets.getChildFile("demo_6_patch_sheets.wav"), rendered,
                   {"Wrecked Bass", "Drone Tides", "Star-Weaver", "Syncy Slink Lead", "The Dream", "Phases"}))
        return 3;
    std::printf("%d preset(s) à revoir\n", problems);
    return problems == 0 ? 0 : 4;
}

int renderWavs(const juce::File& dir, int phase)
{
    for (const auto& sc : scenarios())
    {
        if (phase != 0 && sc.phase != phase)
            continue;
        GrandmotherzProcessor p;
        for (const auto& [from, to] : sc.cables)
            p.connect(from, to);
        p.setArpSettings(sc.arpSettings);
        p.setPlayConfigDetails(0, 2, rate, block);
        RenderPlayHead head;
        head.bpm = sc.hostBpm > 0.0 ? sc.hostBpm : 120.0;
        p.setPlayHead(&head);
        auto params = sc.params;
        if (!sc.sequence.empty())
        {
            p.prepareToPlay(rate, block);
            recordSequence(p, sc.sequenceSlot, sc.sequence);
        }
        for (const auto& [id, v] : params)
            setParam(p, id, v);
        p.prepareToPlay(rate, block); // repart du silence (les séquences restent)

        const int total = static_cast<int>(sc.seconds * rate);
        juce::AudioBuffer<float> out(2, total);
        juce::AudioBuffer<float> buf(2, block);
        for (int start = 0; start < total; start += block)
        {
            const int len = std::min(block, total - start);
            const double t = start / rate;
            if (sc.automation)
            {
                sc.automation(t, params);
                for (const auto& [id, v] : params)
                    setParam(p, id, v);
            }
            juce::MidiBuffer midi;
            for (const auto& n : sc.notes)
            {
                const int on = static_cast<int>(n.on * rate), off = static_cast<int>(n.off * rate);
                if (on >= start && on < start + len)
                    midi.addEvent(juce::MidiMessage::noteOn(1, n.note, 0.8f), on - start);
                if (off >= start && off < start + len)
                    midi.addEvent(juce::MidiMessage::noteOff(1, n.note), off - start);
            }
            head.playing = sc.hostBpm > 0.0;
            head.ppq = t * head.bpm / 60.0;
            buf.setSize(2, len, false, false, true);
            p.processBlock(buf, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom(ch, start, buf, ch, 0, len);
        }

        const auto file = dir.getChildFile(juce::String(sc.name) + ".wav");
        if (!writeWav(file, out))
            return 3;

        const float peak = out.getMagnitude(0, 0, total);
        const float rmsLevel = out.getRMSLevel(0, 0, total);
        std::printf("%-20s crête %6.1f dBFS  RMS %6.1f dBFS  %s\n", sc.name,
                    static_cast<double>(juce::Decibels::gainToDecibels(peak)),
                    static_cast<double>(juce::Decibels::gainToDecibels(rmsLevel)),
                    file.getFullPathName().toRawUTF8());
    }
    return 0;
}

// Captures de l'interface : panneau au repos (Init), puis le preset d'usine le plus câblé.
int renderUi(const juce::File& dir)
{
    auto write = [&dir](const juce::Image& image, const char* name)
    {
        const auto file = dir.getChildFile(name);
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat png;
        if (!out.openedOk() || !png.writeImageToStream(image, out))
            return false;
        std::printf("%s\n", file.getFullPathName().toRawUTF8());
        return true;
    };

    GrandmotherzProcessor processor;
    processor.prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    for (int factor : {1, 2})
        if (!write(
                editor->createComponentSnapshot(editor->getLocalBounds(), true, static_cast<float>(factor)),
                factor == 1 ? "panneau.png" : "panneau@2x.png"))
            return 2;

    const auto& presets = gmz::factoryPresets();
    std::size_t most = 0;
    for (std::size_t i = 1; i < presets.size(); ++i)
        if (presets[i].cables.size() > presets[most].cables.size())
            most = i;
    processor.getPresets().loadFactory(static_cast<int>(most));
    juce::Thread::sleep(200); // timers dus : câbles, barre des presets
    juce::Timer::callPendingTimersSynchronously();
    if (!write(editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f), "patch@2x.png"))
        return 2;
    std::printf("preset câblé : %s\n", presets[most].name.c_str());
    editor.reset();
    processor.releaseResources();
    return 0;
}
} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc == 2 && juce::String(argv[1]) == "--bench")
        return bench();
    const juce::String mode = argc >= 3 ? juce::String(argv[1]) : juce::String();
    if (mode != "--ui" && mode != "--wav" && mode != "--presets")
    {
        std::fprintf(stderr,
                     "usage : GmzRender --ui <dossier> | --wav <dossier> [phase] | --presets <dossier> | "
                     "--bench\n");
        return 1;
    }
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
    dir.createDirectory();
    const int phase = argc >= 4 ? juce::String(argv[3]).getIntValue() : 0;
    if (mode == "--presets")
        return renderPresets(dir);
    return mode == "--ui" ? renderUi(dir) : renderWavs(dir, phase);
}
