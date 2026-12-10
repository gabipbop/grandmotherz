#pragma once

#include "DSP/Utilities.h"

#include <array>
#include <cstdint>

// Arpégiateur / séquenceur (§12) : logique pure, sans allocation, appelée depuis le thread audio.
//
// Toutes les touches du clavier (notes MIDI de la DAW) passent par ArpSeq, qui décide quoi jouer :
//  - à l'arrêt, les touches passent telles quelles (et sont enregistrées en mode REC) ;
//  - en lecture, ARP joue les touches tenues (ordre de jeu, 1 à 3 octaves) et SEQ joue la séquence choisie,
//    transposée par la dernière touche (référence : première note de la séquence, ou do central).
// Les notes produites sortent par un ArpSink (noteOn / noteOff à l'échantillon près) vers le moteur : en
// MONO elles suivent la voix unique (legato = noteOn avant le noteOff), en POLY l'allocateur les fait tourner
// sur les voix pour laisser sonner les releases.
//
// Horloge, par priorité : transport de la DAW en lecture (RATE = division du tempo, calée sur la position),
// CLOCK IN (mode horloge selon le PPQN, ou avance pas à pas), TAP tempo (RATE = division), sinon horloge
// interne (RATE = 20 → 280 pas par minute). Swing sur les paires de pas (0,5 = droit).
namespace gmz
{
enum class ArpMode
{
    arp,
    seq,
    rec
};

enum class ArpDirection
{
    order,           // ordre de jeu / début → fin
    forwardBackward, // aller-retour
    random
};

enum class ClockInMode
{
    clock,
    stepAdvance
};

struct SeqStep
{
    int note = 60;
    bool rest = false;
    bool tie = false;    // continue la note du pas précédent (même note = tenue, autre note = legato)
    bool accent = false; // enveloppe d'accent sur KB VEL OUT
    bool legato = false; // le gate tient jusqu'au pas suivant (notes chevauchées à l'enregistrement)
};

struct Sequence
{
    static constexpr int maxSteps = 256;
    std::array<SeqStep, maxSteps> steps{};
    int length = 0;
};

// Valeurs du panneau (paramètres APVTS).
struct ArpSeqParams
{
    float rate = 0.385f;  // knob RATE 0..1 (≈ 120 pas/min en interne)
    bool triplet = false; // SHIFT + RATE : divisions en triolets quand l'horloge est externe
    ArpMode mode = ArpMode::arp;
    ArpDirection direction = ArpDirection::order;
    int octSeq = 0; // 0..2 : 1 à 3 octaves (ARP) ou séquence 1 à 3 (SEQ / REC)
    bool play = false;
    bool hold = false;
};

// MIDI CLOCK INPUT du firmware : suivre l'horloge et Start / Stop, l'horloge seule, ou rien.
enum class MidiClockIn
{
    clockAndStartStop,
    clockOnly,
    ignore
};

// Réglages globaux du firmware 1.1.3 (state, menu en phase 8).
struct ArpSeqSettings
{
    float swing = 0.5f;                // 0,5 = droit … 0,75
    bool repeatEnds = false;           // aller-retour : répéter la première et la dernière note
    bool deferSequenceChange = false;  // changement de séquence à la fin de la séquence en cours
    bool keyReset = true;              // nouvelle touche (nouveau motif) : le temps repart de zéro
    bool transposeImmediate = false;   // transposition immédiate (sinon au pas suivant)
    bool transposeFromMiddleC = false; // référence de transposition : do central (sinon première note)
    int clockInPpqn = 4;
    ClockInMode clockInMode = ClockInMode::clock;
    int clockOutPpqn = 4;
    bool clockOutAlways = false; // CLOCK OUT même à l'arrêt
    MidiClockIn midiClockIn = MidiClockIn::clockAndStartStop;
    bool midiSongPosition = true; // Song Position Pointer reçu : la lecture repart de cette position
};

// Transport de l'hôte, lu au début de chaque bloc.
struct HostTransport
{
    bool playing = false;
    double bpm = 120.0;
    double ppq = 0.0; // position en noires au début du bloc
};

// Entrées de la section ARP / SEQ CV (patch bay, phase 7). « patched » = un câble est branché.
struct ArpSeqCv
{
    float clockIn = 0.0f, onOff = 0.0f, reset = 0.0f;
    bool clockInPatched = false, onOffPatched = false;
};

struct ArpEvent
{
    enum class Type
    {
        noteOn,
        noteOff
    };
    Type type;
    int note;
    float velocity;
};

class ArpSink
{
public:
    virtual ~ArpSink() = default;
    // offset : échantillon dans la tranche en cours (advance) ; 0 pour les événements des touches.
    virtual void arpEvent(const ArpEvent& e, int offset) noexcept = 0;
};

class ArpSeq
{
public:
    static constexpr int numSequences = 3;

    void prepare(double sampleRate) noexcept;
    void reset(ArpSink& out) noexcept; // coupe la note en cours, oublie les touches (pas les séquences)

    void setParams(const ArpSeqParams& p, ArpSink& out) noexcept;
    void setSettings(const ArpSeqSettings& s) noexcept { settings = s; }
    void setHost(const HostTransport& t) noexcept;
    void setCv(const ArpSeqCv& cv) noexcept { cvIn = cv; }

    // Clavier.
    void keyOn(int note, float velocity, ArpSink& out) noexcept;
    void keyOff(int note, ArpSink& out) noexcept;

    // Boutons du LEFT HAND CONTROLLER. TAP = tap tempo (au moins 3 appuis ; tenu ≥ 1 s = sortie du tap
    // tempo) ; en REC, TIE / REST / ACCENT.
    void tapPress() noexcept;
    void tapRelease() noexcept;
    void tie() noexcept;
    void rest() noexcept;
    void accent() noexcept;

    // Horloge MIDI reçue (24 impulsions par noire), Start / Continue / Stop, Song Position Pointer (en
    // doubles croches). À appeler à la position du message, entre deux advance().
    void midiClockTick() noexcept;
    void midiStart() noexcept;
    void midiContinue() noexcept;
    void midiStop() noexcept;
    void midiSongPosition(int sixteenths) noexcept;

    // Avance de n échantillons, en émettant les notes à leur position.
    void advance(int numSamples, ArpSink& out) noexcept;

    // Sorties internes (patch bay).
    bool isRunning() const noexcept { return running; }
    bool gateOut() const noexcept { return sounding >= 0; }
    float gateOutVolts() const noexcept;
    float kbOutVolts() const noexcept; // 1 V/oct, do central = 0 V
    float clockOutVolts() const noexcept { return clockOut; }
    float accentLevel() const noexcept { return accentEnv; } // 0..1, KB VEL OUT en lecture du séquenceur
    double tempoBpm() const noexcept { return tempo; }
    double positionQuarters() const noexcept { return pos; } // horloge de l'ARP / SEQ, en noires
    bool tapTempoActive() const noexcept { return tapActive; }
    int currentStep() const noexcept { return lastFired; }
    int soundingNote() const noexcept { return sounding; }

    // Durée d'un pas en noires pour une position du knob RATE (horloge externe ou tap) : divisions paires et
    // pointées (ou triolets), de 4 rondes à la quadruple croche.
    static double divisionForKnob(float knob, bool triplet) noexcept;
    static double internalBpmForKnob(float knob) noexcept;

    Sequence& sequence(int i) noexcept { return seqs[static_cast<std::size_t>(clampSeq(i))]; }
    // Les 3 séquences d'un bloc (state du plugin). revision() change à chaque modification.
    const std::array<Sequence, numSequences>& sequences() const noexcept { return seqs; }
    void setSequences(const std::array<Sequence, numSequences>& s) noexcept
    {
        seqs = s;
        ++edits;
    }
    uint32_t revision() const noexcept { return edits; }
    const Sequence& sequence(int i) const noexcept { return seqs[static_cast<std::size_t>(clampSeq(i))]; }

private:
    static int clampSeq(int i) noexcept { return i < 0 ? 0 : (i > 2 ? 2 : i); }
    bool wantsToRun() const noexcept;
    bool clockInActive() const noexcept;
    bool midiClockActive() const noexcept;
    bool externalClock() const noexcept { return hostSynced || clockInActive() || midiClockActive(); }
    bool stepAdvanceMode() const noexcept;
    void updateRunning(ArpSink& out, int offset) noexcept;
    void start() noexcept;
    void stopSounding(ArpSink& out, int offset) noexcept;
    void releasePassthrough(ArpSink& out) noexcept;
    int patternLength() const noexcept;
    int pickIndex(bool consume) noexcept;
    void fireStep(ArpSink& out, int offset, long long gateSamples) noexcept;
    void stepTiming(double pos, long long& index, double& start, double& length) const noexcept;
    double stepQuarters() const noexcept;
    int activeSequence() const noexcept { return clampSeq(params.octSeq); }
    int transposeSemitones() const noexcept;
    void addToPattern(int note) noexcept;
    void removeFromPattern(int note) noexcept;
    void tickAccent() noexcept;

    double sr = 48000.0;
    ArpSeqParams params;
    ArpSeqSettings settings;
    HostTransport host;
    ArpSeqCv cvIn;
    std::array<Sequence, numSequences> seqs{};

    // Touches tenues (ordre d'appui) et motif de l'ARP (ordre d'appui, gardé par HOLD).
    std::array<int, 32> keys{};
    int keyCount = 0;
    std::array<int, 32> pattern{};
    int patternCount = 0;
    std::array<bool, 128> passing{}; // notes passées directement au moteur (arp à l'arrêt)

    // Lecture.
    bool running = false;
    int playingSeq = 0;
    int cursor = -1;    // dernier index joué dans le motif / la séquence
    int lastFired = -1; // pas joué en dernier (REC en direct)
    bool goingUp = true;
    int sounding = -1;           // note dont le gate est haut
    bool holdThrough = false;    // le gate tient jusqu'au pas suivant (tie / legato)
    long long gateOffSample = 0; // fin du gate (horloge en échantillons)
    int transposeKey = -1;
    int lastNote = -1; // dernière note sortie (KB OUT)
    float lastVelocity = 0.8f;
    dsp::Rng rng{0xA5A5u};

    // Horloge.
    double pos = 0.0; // position en noires
    double tempo = 120.0;
    long long lastIndex = -1;
    bool hostSynced = false;
    long long sampleClock = 0;
    // CLOCK IN.
    bool clockInHigh = false;
    long long lastClockEdge = -1, clockPeriod = 0;
    bool resetHigh = false;
    // Horloge MIDI.
    long long lastMidiTick = -1, midiTickPeriod = 0;
    bool midiPlay = false;     // Start / Continue reçu (Stop l'efface)
    bool keepPosition = false; // Continue ou SPP : la lecture ne repart pas de zéro
    // TAP tempo.
    std::array<long long, 3> taps{};
    int tapCount = 0;
    bool tapActive = false;
    double tapBpm = 120.0;
    long long tapDownAt = -1;
    // REC.
    bool armed = false;
    uint32_t edits = 0;
    bool pendingTie = false;
    // Sorties.
    float clockOut = 0.0f;
    float accentEnv = 0.0f, accentRelease = 0.0f;
    int accentAttack = 0;
};
} // namespace gmz
