#include "Sequencer/ArpSeq.h"

#include "Calibration.h"

#include <algorithm>
#include <cmath>

namespace gmz
{
namespace
{
// Divisions en noires, de la plus lente à la plus rapide (tableau des divisions du manuel, CC 90).
constexpr double evenAndDotted[] = {16.0, 12.0, 8.0,   6.0,  4.0,    3.0,   2.0,     1.5,   1.0,
                                    0.75, 0.5,  0.375, 0.25, 0.1875, 0.125, 0.09375, 0.0625};
constexpr double triplets[] = {8.0 / 3.0, 4.0 / 3.0, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0, 1.0 / 12.0, 1.0 / 24.0};

template <std::size_t N> double pick(const double (&table)[N], float knob) noexcept
{
    const float k = std::clamp(knob, 0.0f, 1.0f);
    const auto i = static_cast<std::size_t>(std::lround(k * static_cast<float>(N - 1)));
    return table[std::min(i, N - 1)];
}
} // namespace

double ArpSeq::divisionForKnob(float knob, bool triplet) noexcept
{
    return triplet ? pick(triplets, knob) : pick(evenAndDotted, knob);
}

double ArpSeq::internalBpmForKnob(float knob) noexcept
{
    return cal::arpMinBpm + std::clamp(knob, 0.0f, 1.0f) * (cal::arpMaxBpm - cal::arpMinBpm);
}

void ArpSeq::prepare(double sampleRate) noexcept
{
    sr = sampleRate;
    sampleClock = 0;
    pos = 0.0;
    lastIndex = -1;
}

void ArpSeq::reset(ArpSink& out) noexcept
{
    stopSounding(out, 0);
    releasePassthrough(out);
    running = false;
    keyCount = patternCount = 0;
    cursor = lastFired = -1;
    transposeKey = -1;
    tapCount = 0;
    tapActive = false;
}

// --- Réglages ------------------------------------------------------------------------------------------

void ArpSeq::setParams(const ArpSeqParams& p, ArpSink& out) noexcept
{
    const ArpSeqParams old = params;
    params = p;
    params.octSeq = clampSeq(p.octSeq);

    if (params.mode == ArpMode::rec && (old.mode != ArpMode::rec || old.octSeq != params.octSeq))
        armed = true; // la première entrée effacera la séquence choisie
    if (params.mode != ArpMode::rec)
        pendingTie = false;

    if (old.hold && !params.hold) // HOLD coupé : le motif redevient les touches tenues
    {
        patternCount = keyCount;
        std::copy(keys.begin(), keys.begin() + keyCount, pattern.begin());
    }

    const bool seqMode = params.mode != ArpMode::arp;
    if (running && seqMode && old.octSeq != params.octSeq && !settings.deferSequenceChange)
    {
        playingSeq = params.octSeq;
        cursor = std::min(cursor, seqs[static_cast<std::size_t>(playingSeq)].length - 1);
    }
    if (running && (old.mode == ArpMode::arp) != (params.mode == ArpMode::arp))
    {
        cursor = -1; // passage ARP ↔ SEQ : on repart du début
        playingSeq = params.octSeq;
    }
    updateRunning(out, 0);
}

void ArpSeq::setHost(const HostTransport& t) noexcept
{
    const bool wasSynced = hostSynced;
    host = t;
    hostSynced = t.playing && t.bpm > 0.0;
    if (!hostSynced)
        return;
    pos = t.ppq;
    if (!wasSynced) // le transport démarre : on se cale sur la grille (un pas pile sur la position joue tout
                    // de suite)
    {
        double start = 0.0, length = 0.0;
        stepTiming(pos - 1.0e-6, lastIndex, start, length);
    }
}

// --- Clavier ---------------------------------------------------------------------------------------------

void ArpSeq::addToPattern(int note) noexcept
{
    for (int i = 0; i < patternCount; ++i)
        if (pattern[static_cast<std::size_t>(i)] == note)
            return;
    if (patternCount < static_cast<int>(pattern.size()))
        pattern[static_cast<std::size_t>(patternCount++)] = note;
}

void ArpSeq::removeFromPattern(int note) noexcept
{
    const auto end = pattern.begin() + patternCount;
    const auto it = std::remove(pattern.begin(), end, note);
    patternCount = static_cast<int>(it - pattern.begin());
}

void ArpSeq::keyOn(int note, float velocity, ArpSink& out) noexcept
{
    note = std::clamp(note, 0, 127);
    lastVelocity = velocity;
    const bool othersHeld = keyCount > 0;
    if (std::find(keys.begin(), keys.begin() + keyCount, note) == keys.begin() + keyCount &&
        keyCount < static_cast<int>(keys.size()))
        keys[static_cast<std::size_t>(keyCount++)] = note;

    switch (params.mode)
    {
    case ArpMode::arp:
    {
        const bool newPattern = params.hold ? !othersHeld : patternCount == 0;
        if (params.hold && !othersHeld)
            patternCount = 0;
        addToPattern(note);
        if (newPattern && running && settings.keyReset && !hostSynced)
        {
            pos = 0.0; // nouvelle touche : le temps repart de zéro
            lastIndex = -1;
            cursor = -1;
            goingUp = true;
        }
        break;
    }
    case ArpMode::seq:
        if (running)
        {
            transposeKey = note;
            if (settings.transposeImmediate && sounding >= 0 && lastFired >= 0)
            {
                const auto& st =
                    seqs[static_cast<std::size_t>(playingSeq)].steps[static_cast<std::size_t>(lastFired)];
                const int moved = std::clamp(st.note + transposeSemitones(), 0, 127);
                if (moved != sounding)
                {
                    out.arpEvent({ArpEvent::Type::noteOn, moved, lastVelocity}, 0);
                    out.arpEvent({ArpEvent::Type::noteOff, sounding, 0.0f}, 0);
                    sounding = moved;
                }
            }
        }
        break;
    case ArpMode::rec:
    {
        ++edits;
        auto& seq = seqs[static_cast<std::size_t>(running ? playingSeq : params.octSeq)];
        if (running)
        {
            if (lastFired >= 0 && lastFired < seq.length) // remplace le pas en cours de lecture
            {
                auto& st = seq.steps[static_cast<std::size_t>(lastFired)];
                st.note = note;
                st.rest = false;
            }
        }
        else
        {
            if (armed)
            {
                seq.length = 0;
                armed = false;
            }
            if (othersHeld && seq.length > 0) // notes chevauchées : legato vers ce pas
                seq.steps[static_cast<std::size_t>(seq.length - 1)].legato = true;
            if (seq.length < Sequence::maxSteps)
                seq.steps[static_cast<std::size_t>(seq.length++)] = {note, false, pendingTie, false, false};
            pendingTie = false;
        }
        break;
    }
    }

    updateRunning(out, 0);
    if (!running && !passing[static_cast<std::size_t>(note)])
    {
        passing[static_cast<std::size_t>(note)] = true;
        lastNote = note;
        out.arpEvent({ArpEvent::Type::noteOn, note, velocity}, 0);
    }
}

void ArpSeq::keyOff(int note, ArpSink& out) noexcept
{
    note = std::clamp(note, 0, 127);
    const auto end = keys.begin() + keyCount;
    keyCount = static_cast<int>(std::remove(keys.begin(), end, note) - keys.begin());
    if (params.mode == ArpMode::arp && !params.hold)
        removeFromPattern(note);
    if (passing[static_cast<std::size_t>(note)])
    {
        passing[static_cast<std::size_t>(note)] = false;
        out.arpEvent({ArpEvent::Type::noteOff, note, 0.0f}, 0);
    }
    updateRunning(out, 0);
}

void ArpSeq::releasePassthrough(ArpSink& out) noexcept
{
    for (int n = 0; n < 128; ++n)
        if (passing[static_cast<std::size_t>(n)])
        {
            passing[static_cast<std::size_t>(n)] = false;
            out.arpEvent({ArpEvent::Type::noteOff, n, 0.0f}, 0);
        }
}

// --- Boutons ---------------------------------------------------------------------------------------------

void ArpSeq::tapPress() noexcept
{
    tapDownAt = sampleClock;
    if (externalClock()) // une horloge externe est là : le tap tempo n'a pas d'effet (manuel)
        return;
    if (tapCount > 0 && sampleClock - taps[static_cast<std::size_t>(std::min(tapCount, 3) - 1)] >
                            static_cast<long long>(cal::arpTapMaxGapSeconds * sr))
        tapCount = 0;
    if (tapCount == 3)
    {
        taps[0] = taps[1];
        taps[1] = taps[2];
        tapCount = 2;
    }
    taps[static_cast<std::size_t>(tapCount++)] = sampleClock;
    if (tapCount == 3)
    {
        const double interval = static_cast<double>(taps[2] - taps[0]) / 2.0;
        if (interval > 0.0)
        {
            tapBpm = 60.0 * sr / interval;
            tapActive = true;
        }
    }
}

void ArpSeq::tapRelease() noexcept
{
    if (tapDownAt >= 0 && sampleClock - tapDownAt >= static_cast<long long>(cal::arpTapExitSeconds * sr))
    {
        tapActive = false;
        tapCount = 0;
    }
    tapDownAt = -1;
}

void ArpSeq::tie() noexcept
{
    if (params.mode != ArpMode::rec)
        return;
    ++edits;
    auto& seq = seqs[static_cast<std::size_t>(running ? playingSeq : params.octSeq)];
    if (running)
    {
        if (lastFired >= 0 && lastFired < seq.length)
            seq.steps[static_cast<std::size_t>(lastFired)].tie = true;
    }
    else
    {
        pendingTie = true;
    }
}

void ArpSeq::rest() noexcept
{
    if (params.mode != ArpMode::rec)
        return;
    ++edits;
    auto& seq = seqs[static_cast<std::size_t>(running ? playingSeq : params.octSeq)];
    if (running)
    {
        if (lastFired >= 0 && lastFired < seq.length)
            seq.steps[static_cast<std::size_t>(lastFired)].rest = true;
        return;
    }
    if (armed)
    {
        seq.length = 0;
        armed = false;
    }
    if (seq.length < Sequence::maxSteps)
        seq.steps[static_cast<std::size_t>(seq.length++)] = {60, true, false, false, false};
    pendingTie = false;
}

void ArpSeq::accent() noexcept
{
    if (params.mode != ArpMode::rec)
        return;
    ++edits;
    auto& seq = seqs[static_cast<std::size_t>(running ? playingSeq : params.octSeq)];
    const int i = running ? lastFired : seq.length - 1;
    if (i >= 0 && i < seq.length)
        seq.steps[static_cast<std::size_t>(i)].accent = true;
}

// --- Lecture ---------------------------------------------------------------------------------------------

bool ArpSeq::clockInActive() const noexcept
{
    return cvIn.clockInPatched && settings.clockInMode == ClockInMode::clock && clockPeriod > 0 &&
           lastClockEdge >= 0 &&
           sampleClock - lastClockEdge < static_cast<long long>(cal::arpClockInTimeoutSeconds * sr);
}

bool ArpSeq::midiClockActive() const noexcept
{
    return settings.midiClockIn != MidiClockIn::ignore && midiTickPeriod > 0 && lastMidiTick >= 0 &&
           sampleClock - lastMidiTick < static_cast<long long>(cal::arpClockInTimeoutSeconds * sr);
}

void ArpSeq::midiClockTick() noexcept
{
    if (settings.midiClockIn == MidiClockIn::ignore)
        return;
    if (lastMidiTick >= 0)
        midiTickPeriod = sampleClock - lastMidiTick;
    lastMidiTick = sampleClock;
}

void ArpSeq::midiStart() noexcept
{
    if (settings.midiClockIn != MidiClockIn::clockAndStartStop)
        return;
    midiPlay = true;
    keepPosition = false;
    if (running) // déjà en lecture : retour au début
    {
        start();
        lastIndex = -1;
    }
}

void ArpSeq::midiContinue() noexcept
{
    if (settings.midiClockIn != MidiClockIn::clockAndStartStop)
        return;
    midiPlay = true;
    keepPosition = true;
}

void ArpSeq::midiStop() noexcept
{
    if (settings.midiClockIn == MidiClockIn::clockAndStartStop)
        midiPlay = false;
}

void ArpSeq::midiSongPosition(int sixteenths) noexcept
{
    if (settings.midiClockIn == MidiClockIn::ignore || !settings.midiSongPosition || hostSynced)
        return;
    pos = std::max(0, sixteenths) / 4.0;
    lastIndex = -1;
    keepPosition = true;
}

bool ArpSeq::stepAdvanceMode() const noexcept
{
    return cvIn.clockInPatched && settings.clockInMode == ClockInMode::stepAdvance;
}

bool ArpSeq::wantsToRun() const noexcept
{
    const bool on = cvIn.onOffPatched ? cvIn.onOff > cal::arpCvThresholdVolts : (params.play || midiPlay);
    if (!on)
        return false;
    if (params.mode == ArpMode::arp)
        return patternCount > 0;
    return seqs[static_cast<std::size_t>(running ? playingSeq : params.octSeq)].length > 0;
}

void ArpSeq::updateRunning(ArpSink& out, int offset) noexcept
{
    const bool want = wantsToRun();
    if (want && !running)
    {
        releasePassthrough(out);
        running = true;
        start();
    }
    else if (!want && running)
    {
        running = false;
        stopSounding(out, offset);
        cursor = lastFired = -1;
    }
}

void ArpSeq::start() noexcept
{
    playingSeq = params.octSeq;
    cursor = lastFired = -1;
    goingUp = true;
    transposeKey = -1;
    if (!hostSynced && !keepPosition)
    {
        pos = 0.0; // le premier pas joue tout de suite
        lastIndex = -1;
    }
    keepPosition = false;
}

void ArpSeq::stopSounding(ArpSink& out, int offset) noexcept
{
    if (sounding >= 0)
        out.arpEvent({ArpEvent::Type::noteOff, sounding, 0.0f}, offset);
    sounding = -1;
    holdThrough = false;
}

int ArpSeq::patternLength() const noexcept
{
    if (params.mode == ArpMode::arp)
        return patternCount * (params.octSeq + 1);
    return seqs[static_cast<std::size_t>(playingSeq)].length;
}

// Index suivant selon DIRECTION. consume = false : simple coup d'œil (aléatoire : inconnu, -1).
int ArpSeq::pickIndex(bool consume) noexcept
{
    const int length = patternLength();
    if (length <= 0)
        return -1;
    int c = std::min(cursor, length - 1);
    bool up = goingUp;
    int next = 0;
    switch (params.direction)
    {
    case ArpDirection::order:
        next = c < 0 ? 0 : (c + 1) % length;
        break;
    case ArpDirection::forwardBackward:
        if (c < 0 || length == 1)
        {
            next = 0;
            up = true;
        }
        else if (up)
        {
            if (c < length - 1)
                next = c + 1;
            else
            {
                up = false;
                next = settings.repeatEnds ? length - 1 : std::max(0, length - 2);
            }
        }
        else
        {
            if (c > 0)
                next = c - 1;
            else
            {
                up = true;
                next = settings.repeatEnds ? 0 : std::min(length - 1, 1);
            }
        }
        break;
    case ArpDirection::random:
        if (!consume)
            return -1;
        next = static_cast<int>(rng.next() % static_cast<uint32_t>(length));
        break;
    }
    if (consume)
    {
        cursor = next;
        goingUp = up;
    }
    return next;
}

int ArpSeq::transposeSemitones() const noexcept
{
    if (transposeKey < 0)
        return 0;
    int reference = 60;
    if (!settings.transposeFromMiddleC)
    {
        const auto& seq = seqs[static_cast<std::size_t>(playingSeq)];
        for (int i = 0; i < seq.length; ++i)
            if (!seq.steps[static_cast<std::size_t>(i)].rest)
            {
                reference = seq.steps[static_cast<std::size_t>(i)].note;
                break;
            }
    }
    return transposeKey - reference;
}

void ArpSeq::fireStep(ArpSink& out, int offset, long long gateSamples) noexcept
{
    int note = -1;
    bool tieStep = false, hold = false, accentStep = false;

    if (params.mode == ArpMode::arp)
    {
        const int i = pickIndex(true);
        if (i < 0 || patternCount == 0)
        {
            stopSounding(out, offset);
            return;
        }
        lastFired = i;
        note = pattern[static_cast<std::size_t>(i % patternCount)] + 12 * (i / patternCount);
    }
    else
    {
        // Changement de séquence différé : appliqué quand la séquence repart du début.
        if (settings.deferSequenceChange && playingSeq != params.octSeq && cursor >= 0 &&
            pickIndex(false) == 0)
        {
            playingSeq = params.octSeq;
            cursor = -1;
        }
        const auto& seq = seqs[static_cast<std::size_t>(playingSeq)];
        const int i = pickIndex(true);
        if (i < 0)
        {
            stopSounding(out, offset);
            return;
        }
        lastFired = i;
        const auto& st = seq.steps[static_cast<std::size_t>(i)];
        if (st.rest)
        {
            stopSounding(out, offset);
            return;
        }
        note = st.note + transposeSemitones();
        tieStep = st.tie;
        accentStep = st.accent;
        const int peek = pickIndex(false);
        hold =
            st.legato || (peek >= 0 && peek < seq.length && seq.steps[static_cast<std::size_t>(peek)].tie &&
                          !seq.steps[static_cast<std::size_t>(peek)].rest);
    }
    note = std::clamp(note, 0, 127);

    if (sounding >= 0 && (tieStep || holdThrough))
    {
        // Tie ou legato : la note tient ; une autre note arrive en legato (noteOn avant noteOff).
        if (note != sounding)
        {
            out.arpEvent({ArpEvent::Type::noteOn, note, lastVelocity}, offset);
            out.arpEvent({ArpEvent::Type::noteOff, sounding, 0.0f}, offset);
        }
    }
    else
    {
        if (sounding >= 0)
            out.arpEvent({ArpEvent::Type::noteOff, sounding, 0.0f}, offset);
        out.arpEvent({ArpEvent::Type::noteOn, note, lastVelocity}, offset);
    }
    sounding = note;
    lastNote = note;
    holdThrough = hold;
    gateOffSample = sampleClock + std::max<long long>(1, gateSamples);
    if (accentStep)
        accentAttack = std::max(1, static_cast<int>(cal::arpAccentAttackSeconds * sr));
}

double ArpSeq::stepQuarters() const noexcept
{
    if (hostSynced || clockInActive() || tapActive)
        return divisionForKnob(params.rate, params.triplet);
    return 1.0; // horloge interne : un pas par temps
}

// Pas (index absolu) qui contient la position, avec le swing sur les paires de pas.
void ArpSeq::stepTiming(double p, long long& index, double& start, double& length) const noexcept
{
    const double d = stepQuarters();
    const double swing = std::clamp(static_cast<double>(settings.swing), 0.5, 0.75);
    const double pair = std::floor((p + 1.0e-9) / (2.0 * d));
    const double within = p - pair * 2.0 * d;
    const bool second = within + 1.0e-9 >= 2.0 * d * swing;
    index = static_cast<long long>(pair) * 2 + (second ? 1 : 0);
    start = pair * 2.0 * d + (second ? 2.0 * d * swing : 0.0);
    length = second ? 2.0 * d * (1.0 - swing) : 2.0 * d * swing;
}

void ArpSeq::tickAccent() noexcept
{
    if (accentAttack > 0)
    {
        const float step = 1.0f / std::max(1.0f, static_cast<float>(cal::arpAccentAttackSeconds * sr));
        accentEnv = std::min(1.0f, accentEnv + step);
        if (--accentAttack == 0)
            accentEnv = 1.0f;
    }
    else
    {
        accentEnv *= accentRelease;
    }
}

void ArpSeq::advance(int numSamples, ArpSink& out) noexcept
{
    accentRelease = static_cast<float>(std::exp(-1.0 / (cal::arpAccentReleaseSeconds * sr)));
    const auto threshold = cal::arpCvThresholdVolts;

    for (int n = 0; n < numSamples; ++n)
    {
        // Entrées CV.
        const bool resetNow = cvIn.reset > threshold;
        if (resetNow && !resetHigh)
        {
            cursor = -1; // retour au début du motif, sans arrêter
            goingUp = true;
        }
        resetHigh = resetNow;
        updateRunning(out, n);

        const bool clockNow = cvIn.clockInPatched && cvIn.clockIn > threshold;
        if (clockNow && !clockInHigh)
        {
            if (lastClockEdge >= 0)
                clockPeriod = sampleClock - lastClockEdge;
            lastClockEdge = sampleClock;
            if (stepAdvanceMode() && running)
            {
                const long long gate =
                    clockPeriod > 0
                        ? static_cast<long long>(static_cast<double>(clockPeriod) * cal::arpGateFraction)
                        : static_cast<long long>(0.05 * sr);
                fireStep(out, n, gate);
            }
        }
        clockInHigh = clockNow;

        // Tempo selon la source d'horloge.
        if (hostSynced)
            tempo = host.bpm;
        else if (clockInActive())
            tempo = 60.0 * sr / (static_cast<double>(clockPeriod) * std::max(1, settings.clockInPpqn));
        else if (midiClockActive())
            tempo = 60.0 * sr / (static_cast<double>(midiTickPeriod) * 24.0);
        else if (tapActive)
            tempo = tapBpm;
        else
            tempo = internalBpmForKnob(params.rate);

        // Pas déclenchés par le temps.
        if (running && !stepAdvanceMode())
        {
            long long index = 0;
            double start = 0.0, length = 0.0;
            stepTiming(pos, index, start, length);
            if (index != lastIndex)
            {
                lastIndex = index;
                const double samplesPerQuarter = 60.0 / tempo * sr;
                fireStep(out, n, static_cast<long long>(length * samplesPerQuarter * cal::arpGateFraction));
            }
        }

        // Fin du gate.
        if (sounding >= 0 && !holdThrough && sampleClock >= gateOffSample)
        {
            out.arpEvent({ArpEvent::Type::noteOff, sounding, 0.0f}, n);
            sounding = -1;
        }

        // CLOCK OUT : PPQN réglable, rapport cyclique 50 %.
        const double pulses = pos * std::max(1, settings.clockOutPpqn);
        clockOut = (running || settings.clockOutAlways) && pulses - std::floor(pulses) < 0.5
                       ? cal::arpClockOutVolts
                       : 0.0f;

        tickAccent();
        pos += tempo / 60.0 / sr;
        ++sampleClock;
        if (tapDownAt >= 0 && tapActive &&
            sampleClock - tapDownAt >= static_cast<long long>(cal::arpTapExitSeconds * sr))
        {
            tapActive = false; // TAP tenu ~1 s : sortie du tap tempo
            tapCount = 0;
        }
    }
}

float ArpSeq::gateOutVolts() const noexcept
{
    return sounding >= 0 ? cal::arpGateVolts : 0.0f;
}

float ArpSeq::kbOutVolts() const noexcept
{
    return lastNote >= 0 ? static_cast<float>(lastNote - 60) / 12.0f : 0.0f;
}
} // namespace gmz
