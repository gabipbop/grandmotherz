// GmzRender : outils hors temps réel.
//   GmzRender --ui <dossier>             capture PNG du panneau (taille de base et ×2)
//   GmzRender --wav <dossier> [phase]    rendus WAV 48 kHz / 24 bits des scénarios d'écoute d'une phase
//                                        (toutes si absente ; docs/LISTENING_CHECKLIST.md)
//   GmzRender --bench                    charge CPU du processor complet (MONO et POLY 8 voix, ×4)
// Les rendus passent par le processor complet (paramètres APVTS, MIDI à l'échantillon, suréchantillonnage
// ×4).
#include "Parameters.h"
#include "PluginProcessor.h"
#include "UI/Panel.h"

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
        automation; // valeurs qui bougent dans le temps
    gmz::Cables cables{};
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
    shScenario.cables.cutoffIn = gmz::CvSource::sampleHold;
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

int renderWavs(const juce::File& dir, int phase)
{
    for (const auto& sc : scenarios())
    {
        if (phase != 0 && sc.phase != phase)
            continue;
        GrandmotherzProcessor p;
        p.setCables(sc.cables);
        p.setPlayConfigDetails(0, 2, rate, block);
        auto params = sc.params;
        for (const auto& [id, v] : params)
            setParam(p, id, v);
        p.prepareToPlay(rate, block);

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
            buf.setSize(2, len, false, false, true);
            p.processBlock(buf, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom(ch, start, buf, ch, 0, len);
        }

        const auto file = dir.getChildFile(juce::String(sc.name) + ".wav");
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor(
            stream,
            juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
        if (writer == nullptr || !writer->writeFromAudioSampleBuffer(out, 0, total))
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

int renderUi(const juce::File& dir)
{
    for (int factor : {1, 2})
    {
        gmz::ui::Panel panel;
        panel.setSize(gmz::ui::Panel::baseWidth * factor, gmz::ui::Panel::baseHeight * factor);
        const auto image = panel.createComponentSnapshot(panel.getLocalBounds(), true, 1.0f);
        const auto file = dir.getChildFile(factor == 1 ? "panneau.png" : "panneau@2x.png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat png;
        if (!out.openedOk() || !png.writeImageToStream(image, out))
            return 2;
        std::printf("%s\n", file.getFullPathName().toRawUTF8());
    }
    return 0;
}
} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc == 2 && juce::String(argv[1]) == "--bench")
        return bench();
    const juce::String mode = argc >= 3 ? juce::String(argv[1]) : juce::String();
    if (mode != "--ui" && mode != "--wav")
    {
        std::fprintf(stderr, "usage : GmzRender --ui <dossier> | --wav <dossier> [phase] | --bench\n");
        return 1;
    }
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
    dir.createDirectory();
    const int phase = argc >= 4 ? juce::String(argv[3]).getIntValue() : 0;
    return mode == "--ui" ? renderUi(dir) : renderWavs(dir, phase);
}
