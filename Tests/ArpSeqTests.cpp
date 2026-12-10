// Tests de l'arpégiateur / séquenceur (§12) : horloges, directions, octaves, HOLD, swing, tap tempo, REC à
// l'arrêt et en direct, ties, legato, accents, transposition, entrées CV.
#include "Sequencer/ArpSeq.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <vector>

using namespace gmz;
using Catch::Approx;

namespace
{
constexpr double sr = 48000.0;

struct Ev
{
    long long at; // échantillon absolu
    bool on;
    int note;
};

// Enregistre les événements avec leur position absolue.
struct Recorder final : ArpSink
{
    std::vector<Ev> events;
    long long base = 0;
    void arpEvent(const ArpEvent& e, int offset) noexcept override
    {
        events.push_back({base + offset, e.type == ArpEvent::Type::noteOn, e.note});
    }
    std::vector<int> onNotes() const
    {
        std::vector<int> n;
        for (const auto& e : events)
            if (e.on)
                n.push_back(e.note);
        return n;
    }
    std::vector<long long> onTimes() const
    {
        std::vector<long long> t;
        for (const auto& e : events)
            if (e.on)
                t.push_back(e.at);
        return t;
    }
};

struct Rig
{
    ArpSeq arp;
    Recorder rec;
    ArpSeqParams params;

    Rig()
    {
        arp.prepare(sr);
        params.rate = knobForBpm(120.0);
    }
    static float knobForBpm(double bpm) { return static_cast<float>((bpm - 20.0) / 260.0); }
    void apply() { arp.setParams(params, rec); }
    void run(double seconds, int chunk = 256)
    {
        auto n = static_cast<long long>(seconds * sr);
        while (n > 0)
        {
            const int len = static_cast<int>(std::min<long long>(chunk, n));
            arp.advance(len, rec);
            rec.base += len;
            n -= len;
        }
    }
    void key(int note) { arp.keyOn(note, 0.8f, rec); }
    void up(int note) { arp.keyOff(note, rec); }
};

std::vector<int> firstN(const std::vector<int>& v, std::size_t n)
{
    return {v.begin(), v.begin() + static_cast<std::ptrdiff_t>(std::min(n, v.size()))};
}
} // namespace

TEST_CASE("ARP/SEQ : à l'arrêt, les touches passent directement", "[arpseq]")
{
    Rig r;
    r.apply();
    r.key(60);
    r.up(60);
    REQUIRE(r.rec.events.size() == 2);
    REQUIRE(r.rec.events[0].on);
    REQUIRE(r.rec.events[1].note == 60);
    REQUIRE_FALSE(r.rec.events[1].on);
}

TEST_CASE("ARP : horloge interne à 120 pas/min, ordre de jeu, gate à 50 %", "[arpseq][arp]")
{
    Rig r;
    r.params.play = true;
    r.apply();
    r.key(67);
    r.key(60);
    r.key(64);
    r.run(2.05);
    REQUIRE(firstN(r.rec.onNotes(), 5) == std::vector<int>{67, 60, 64, 67, 60});
    const auto t = r.rec.onTimes();
    REQUIRE(t[0] == 0); // la première touche démarre le motif tout de suite
    for (std::size_t i = 1; i < 5; ++i)
        REQUIRE(static_cast<double>(t[i] - t[i - 1]) == Approx(0.5 * sr).margin(2.0));
    // Le premier noteOff du motif tombe à mi-pas.
    for (const auto& e : r.rec.events)
        if (!e.on && e.note == 60 && e.at > t[1])
        {
            REQUIRE(static_cast<double>(e.at - t[1]) == Approx(0.25 * sr).margin(2.0));
            break;
        }
}

TEST_CASE("ARP : 3 octaves, aller-retour, aller-retour avec répétition, aléatoire", "[arpseq][arp]")
{
    const auto play = [](ArpDirection dir, int octSeq, bool repeat, std::size_t n)
    {
        Rig r;
        r.params.play = true;
        r.params.direction = dir;
        r.params.octSeq = octSeq;
        r.params.rate = 1.0f; // 280 pas/min
        ArpSeqSettings s;
        s.repeatEnds = repeat;
        r.arp.setSettings(s);
        r.apply();
        for (int k : {60, 64, 67})
            r.key(k);
        r.run(0.22 * static_cast<double>(n));
        return firstN(r.rec.onNotes(), n);
    };
    REQUIRE(play(ArpDirection::order, 2, false, 10) ==
            std::vector<int>{60, 64, 67, 72, 76, 79, 84, 88, 91, 60});
    REQUIRE(play(ArpDirection::forwardBackward, 0, false, 8) ==
            std::vector<int>{60, 64, 67, 64, 60, 64, 67, 64});
    REQUIRE(play(ArpDirection::forwardBackward, 0, true, 8) ==
            std::vector<int>{60, 64, 67, 67, 64, 60, 60, 64});

    const auto rnd = play(ArpDirection::random, 0, false, 40);
    REQUIRE(rnd.size() == 40);
    bool varied = false;
    for (int n : rnd)
    {
        REQUIRE((n == 60 || n == 64 || n == 67));
        varied = varied || n != rnd[0];
    }
    REQUIRE(varied);
}

TEST_CASE("ARP : HOLD ajoute les notes tenues ensemble, nouveau motif après relâchement complet",
          "[arpseq][arp]")
{
    Rig r;
    r.params.play = true;
    r.params.hold = true;
    r.params.rate = 1.0f;
    r.apply();
    r.key(60);
    r.key(64);
    r.up(60);
    r.up(64);
    r.run(0.9);
    auto n = r.rec.onNotes();
    REQUIRE(firstN(n, 4) == std::vector<int>{60, 64, 60, 64});

    r.rec.events.clear();
    r.key(67); // toutes les touches relâchées : nouveau motif
    r.key(72); // tenue avec 67 : s'ajoute
    r.up(67);
    r.up(72);
    r.run(0.9);
    n = r.rec.onNotes();
    REQUIRE(firstN(n, 4) == std::vector<int>{67, 72, 67, 72});

    // HOLD coupé, plus de touche : le motif se vide et l'arp se tait.
    r.params.hold = false;
    r.apply();
    r.rec.events.clear();
    r.run(0.5);
    REQUIRE(r.rec.onNotes().empty());
    REQUIRE_FALSE(r.arp.gateOut());
}

TEST_CASE("ARP : synchro sur le transport de la DAW (doubles croches à 120 BPM)", "[arpseq][sync]")
{
    Rig r;
    r.params.play = true;
    r.params.rate = 0.0f;
    // Doubles croches : chercher la position du knob qui donne 0,25 noire.
    for (float k = 0.0f; k <= 1.0f; k += 0.001f)
        if (ArpSeq::divisionForKnob(k, false) == 0.25)
        {
            r.params.rate = k;
            break;
        }
    REQUIRE(ArpSeq::divisionForKnob(r.params.rate, false) == 0.25);
    r.apply();
    r.key(60);
    r.key(67);
    // Blocs de 256 avec la position de l'hôte, transport lancé à 0.
    HostTransport t;
    t.playing = true;
    t.bpm = 120.0;
    for (int b = 0; b < 200; ++b)
    {
        t.ppq = static_cast<double>(b) * 256.0 / sr * 2.0;
        r.arp.setHost(t);
        r.arp.advance(256, r.rec);
        r.rec.base += 256;
    }
    const auto times = r.rec.onTimes();
    REQUIRE(times.size() >= 8);
    for (std::size_t i = 0; i < 8; ++i)
        REQUIRE(static_cast<double>(times[i]) == Approx(static_cast<double>(i) * 0.125 * sr).margin(1.0));
    REQUIRE(r.arp.tempoBpm() == Approx(120.0));
}

TEST_CASE("ARP : divisions paires, pointées et triolets", "[arpseq][sync]")
{
    REQUIRE(ArpSeq::divisionForKnob(0.0f, false) == 16.0);              // 4 rondes
    REQUIRE(ArpSeq::divisionForKnob(1.0f, false) == 0.0625);            // quadruple croche
    REQUIRE(ArpSeq::divisionForKnob(0.0f, true) == Approx(8.0 / 3.0));  // ronde en triolet
    REQUIRE(ArpSeq::divisionForKnob(1.0f, true) == Approx(1.0 / 24.0)); // quadruple croche en triolet
    bool dotted = false;
    for (float k = 0.0f; k <= 1.0f; k += 0.01f)
        dotted = dotted || ArpSeq::divisionForKnob(k, false) == 0.75; // croche pointée
    REQUIRE(dotted);
    REQUIRE(ArpSeq::internalBpmForKnob(0.0f) == Approx(20.0));
    REQUIRE(ArpSeq::internalBpmForKnob(1.0f) == Approx(280.0));
}

TEST_CASE("ARP : swing, les pas impairs sont retardés", "[arpseq][swing]")
{
    Rig r;
    ArpSeqSettings s;
    s.swing = 2.0f / 3.0f;
    r.arp.setSettings(s);
    r.params.play = true;
    r.apply();
    r.key(60);
    r.key(64);
    r.run(2.1);
    const auto t = r.rec.onTimes();
    REQUIRE(t.size() >= 4);
    // Paire de pas = 1 s à 120 pas/min : le 2e pas tombe aux 2/3 de la paire.
    REQUIRE(static_cast<double>(t[1] - t[0]) == Approx(2.0 / 3.0 * sr).margin(2.0));
    REQUIRE(static_cast<double>(t[2] - t[0]) == Approx(1.0 * sr).margin(2.0));
}

TEST_CASE("TAP tempo : 3 appuis fixent le tempo, tenu 1 s pour sortir", "[arpseq][tap]")
{
    Rig r;
    r.apply();
    for (int i = 0; i < 3; ++i)
    {
        r.arp.tapPress();
        r.run(0.01);
        r.arp.tapRelease();
        r.run(0.39); // un appui toutes les 0,4 s = 150 BPM
    }
    REQUIRE(r.arp.tapTempoActive());
    REQUIRE(r.arp.tempoBpm() == Approx(150.0).margin(0.5));

    r.arp.tapPress();
    r.run(1.1);
    r.arp.tapRelease();
    REQUIRE_FALSE(r.arp.tapTempoActive());
}

TEST_CASE("SEQ : enregistrement à l'arrêt (rest, tie, legato, accent) puis lecture", "[arpseq][seq]")
{
    Rig r;
    r.params.mode = ArpMode::rec;
    r.apply();
    // Pas 0 : 48. Pas 1 : silence. Pas 2 : 51 en legato vers le pas 3 (55 joué pendant que 51 est tenu).
    // Pas 4 : tie + 55 (même note : tenue). Pas 5 : 58 avec accent.
    r.key(48);
    r.up(48);
    r.arp.rest();
    r.key(51);
    r.key(55);
    r.up(51);
    r.up(55);
    r.arp.tie();
    r.key(55);
    r.up(55);
    r.key(58);
    r.up(58);
    r.arp.accent();

    const auto& seq = r.arp.sequence(0);
    REQUIRE(seq.length == 6);
    REQUIRE(seq.steps[0].note == 48);
    REQUIRE(seq.steps[1].rest);
    REQUIRE(seq.steps[2].legato);
    REQUIRE(seq.steps[3].note == 55);
    REQUIRE(seq.steps[4].tie);
    REQUIRE(seq.steps[5].accent);

    // Lecture.
    r.rec.events.clear();
    r.params.mode = ArpMode::seq;
    r.params.play = true;
    r.apply();
    r.run(3.05);
    const auto& ev = r.rec.events;
    // 48 on/off, (rest), 51 on, 55 on AVANT le off de 51 (legato), pas de nouveau 55 au pas 4 (tie), 58 on.
    std::vector<std::pair<bool, int>> seen;
    for (const auto& e : ev)
        seen.emplace_back(e.on, e.note);
    const std::vector<std::pair<bool, int>> expected = {{true, 48},  {false, 48}, {true, 51}, {true, 55},
                                                        {false, 51}, {false, 55}, {true, 58}, {false, 58}};
    REQUIRE(seen.size() >= expected.size());
    REQUIRE(std::vector<std::pair<bool, int>>(seen.begin(), seen.begin() + 8) == expected);
    // Le 55 tient sur les pas 3 et 4 : son noteOff tombe dans le pas 4 (à 2,25 s), pas dans le pas 3.
    for (const auto& e : ev)
        if (!e.on && e.note == 55)
            REQUIRE(static_cast<double>(e.at) == Approx(2.25 * sr).margin(2.0));
}

TEST_CASE("SEQ : accent = enveloppe rapide sur KB VEL OUT", "[arpseq][seq]")
{
    Rig r;
    r.params.mode = ArpMode::rec;
    r.apply();
    r.key(60);
    r.up(60);
    r.arp.accent();
    r.key(62);
    r.up(62);
    r.params.mode = ArpMode::seq;
    r.params.play = true;
    r.apply();
    float peak = 0.0f;
    for (int i = 0; i < 480; ++i) // 10 ms
    {
        r.arp.advance(1, r.rec);
        peak = std::max(peak, r.arp.accentLevel());
    }
    REQUIRE(peak > 0.95f);
    r.run(0.4);
    REQUIRE(r.arp.accentLevel() < 0.01f);
    r.run(0.15); // pas 1 (62) sans accent
    REQUIRE(r.arp.accentLevel() < 0.01f);
}

TEST_CASE("SEQ : la première note en REC efface la séquence, REC en lecture remplace en direct",
          "[arpseq][seq][rec]")
{
    Rig r;
    r.params.mode = ArpMode::rec;
    r.apply();
    for (int n : {40, 41, 42, 43})
    {
        r.key(n);
        r.up(n);
    }
    REQUIRE(r.arp.sequence(0).length == 4);

    // Sortir puis revenir en REC à l'arrêt : la première note efface tout.
    r.params.mode = ArpMode::seq;
    r.apply();
    r.params.mode = ArpMode::rec;
    r.apply();
    r.key(50);
    r.up(50);
    REQUIRE(r.arp.sequence(0).length == 1);
    REQUIRE(r.arp.sequence(0).steps[0].note == 50);
    r.key(52);
    r.up(52);
    r.key(53);
    r.up(53);

    // REC en lecture : la touche remplace le pas en cours de lecture, la longueur ne change pas.
    r.params.play = true;
    r.apply();
    r.run(0.6); // pas 0 puis pas 1 (52) en cours
    REQUIRE(r.arp.currentStep() == 1);
    r.key(57);
    r.up(57);
    r.arp.rest(); // et REST transforme le même pas en silence
    REQUIRE(r.arp.sequence(0).length == 3);
    REQUIRE(r.arp.sequence(0).steps[1].note == 57);
    REQUIRE(r.arp.sequence(0).steps[1].rest);
}

TEST_CASE("SEQ : transposition par la note jouée (référence = première note)", "[arpseq][seq]")
{
    Rig r;
    r.params.mode = ArpMode::rec;
    r.apply();
    for (int n : {48, 51, 55})
    {
        r.key(n);
        r.up(n);
    }
    r.rec.events.clear(); // les touches enregistrées sont passées au moteur
    r.params.mode = ArpMode::seq;
    r.params.play = true;
    r.apply();
    r.run(1.45); // 48 51 55
    r.key(53);   // +5 demi-tons à partir du pas suivant
    r.up(53);
    r.run(1.5);
    REQUIRE(firstN(r.rec.onNotes(), 6) == std::vector<int>{48, 51, 55, 53, 56, 60});
}

TEST_CASE("SEQ : 3 séquences, OCT/SEQ choisit celle qui joue", "[arpseq][seq]")
{
    Rig r;
    for (int s = 0; s < 3; ++s)
    {
        r.params.mode = ArpMode::rec;
        r.params.octSeq = s;
        r.apply();
        r.key(60 + s);
        r.up(60 + s);
    }
    r.params.mode = ArpMode::seq;
    r.params.octSeq = 2;
    r.params.play = true;
    r.apply();
    r.rec.events.clear();
    r.run(0.6);
    REQUIRE(r.rec.onNotes() == std::vector<int>{62, 62});
}

TEST_CASE("ARP/SEQ CV : ON/OFF IN, RESET IN et CLOCK IN en avance pas à pas", "[arpseq][cv]")
{
    Rig r;
    ArpSeqSettings s;
    s.clockInMode = ClockInMode::stepAdvance;
    r.arp.setSettings(s);
    r.apply();
    ArpSeqCv cv;
    cv.onOffPatched = true;
    cv.clockInPatched = true;
    cv.onOff = 5.0f; // joue
    r.arp.setCv(cv);
    r.key(60);
    r.key(64);
    r.key(67);
    r.run(1.0);
    REQUIRE(r.arp.isRunning());
    REQUIRE(r.rec.onNotes().empty()); // en avance pas à pas, rien sans impulsion

    const auto pulse = [&]
    {
        cv.clockIn = 5.0f;
        r.arp.setCv(cv);
        r.run(0.01);
        cv.clockIn = 0.0f;
        r.arp.setCv(cv);
        r.run(0.1);
    };
    pulse();
    pulse();
    REQUIRE(r.rec.onNotes() == std::vector<int>{60, 64});

    cv.reset = 5.0f; // retour au début
    r.arp.setCv(cv);
    r.run(0.01);
    cv.reset = 0.0f;
    r.arp.setCv(cv);
    pulse();
    REQUIRE(r.rec.onNotes() == std::vector<int>{60, 64, 60});

    cv.onOff = 0.0f; // arrêt
    r.arp.setCv(cv);
    r.run(0.01);
    REQUIRE_FALSE(r.arp.isRunning());
    REQUIRE_FALSE(r.arp.gateOut());
}

TEST_CASE("ARP/SEQ : CLOCK IN en mode horloge (4 PPQN) donne le tempo", "[arpseq][cv]")
{
    Rig r;
    r.apply();
    ArpSeqCv cv;
    cv.clockInPatched = true;
    // 4 impulsions par noire à 100 BPM : une toutes les 0,15 s.
    for (int i = 0; i < 6; ++i)
    {
        cv.clockIn = 5.0f;
        r.arp.setCv(cv);
        r.run(0.01);
        cv.clockIn = 0.0f;
        r.arp.setCv(cv);
        r.run(0.14);
    }
    REQUIRE(r.arp.tempoBpm() == Approx(100.0).margin(0.5));
}

TEST_CASE("ARP/SEQ : CLOCK OUT bat en lecture, GATE OUT et KB OUT suivent la note", "[arpseq][cv]")
{
    Rig r;
    r.params.play = true;
    r.apply();
    r.key(72);
    int edges = 0;
    bool high = false;
    for (int i = 0; i < static_cast<int>(sr); ++i) // 1 s à 120 pas/min = 2 noires = 8 impulsions
    {
        r.arp.advance(1, r.rec);
        const bool h = r.arp.clockOutVolts() > 2.5f;
        edges += h && !high ? 1 : 0;
        high = h;
        if (i == 100)
        {
            REQUIRE(r.arp.gateOutVolts() == Approx(8.0f));
            REQUIRE(r.arp.kbOutVolts() == Approx(1.0f));
        }
    }
    REQUIRE(edges == 8);
}

TEST_CASE("ARP/SEQ : horloge MIDI (24 PPQN), Start / Stop, Song Position Pointer", "[arpseq][midiclock]")
{
    // 24 impulsions par noire à 90 BPM, envoyées pendant `seconds`.
    const auto clock = [](Rig& r, double seconds)
    {
        const double period = 60.0 / 90.0 / 24.0;
        for (double t = 0.0; t < seconds; t += period)
        {
            r.arp.midiClockTick();
            r.run(period, 64);
        }
    };

    Rig r;
    r.apply(); // PLAY éteint
    r.key(60);
    r.key(64);
    r.rec.events.clear();
    clock(r, 0.5);
    REQUIRE_FALSE(r.arp.isRunning());
    r.arp.midiStart(); // Start : la lecture démarre
    clock(r, 2.0);
    REQUIRE(r.arp.isRunning());
    REQUIRE(r.arp.tempoBpm() == Approx(90.0).epsilon(0.01));
    r.arp.midiStop();
    clock(r, 0.2);
    REQUIRE_FALSE(r.arp.isRunning());

    // SPP à la mesure 2 (16 doubles croches), puis Continue : la lecture reprend à la noire 4.
    r.arp.midiSongPosition(16);
    r.arp.midiContinue();
    r.run(1.0 / sr, 1);
    REQUIRE(r.arp.isRunning());
    REQUIRE(r.arp.positionQuarters() == Approx(4.0).margin(0.01));

    // Horloge seule : Start / Stop ignorés, mais le tempo suit.
    Rig only;
    ArpSeqSettings s;
    s.midiClockIn = MidiClockIn::clockOnly;
    only.arp.setSettings(s);
    only.apply();
    only.key(60);
    only.arp.midiStart();
    clock(only, 1.0);
    REQUIRE_FALSE(only.arp.isRunning());
    only.params.play = true;
    only.apply();
    clock(only, 1.0);
    REQUIRE(only.arp.tempoBpm() == Approx(90.0).epsilon(0.01));

    // Tout ignorer : l'horloge interne reste maîtresse.
    Rig deaf;
    s.midiClockIn = MidiClockIn::ignore;
    deaf.arp.setSettings(s);
    deaf.params.play = true;
    deaf.apply();
    deaf.key(60);
    clock(deaf, 1.0);
    REQUIRE(deaf.arp.tempoBpm() == Approx(120.0).epsilon(0.01));
}
