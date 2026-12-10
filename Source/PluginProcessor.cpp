#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"
#include "State.h"

GrandmotherzProcessor::GrandmotherzProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Instrument In", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "GRANDMOTHERZ", gmz::params::createLayout())
{
    namespace p = gmz::params;
    const auto get = [this](const char* id) { return state.getRawParameterValue(id); };
    raw = {
        get(p::glide),     get(p::legatoGlide),  get(p::osc1Octave),   get(p::osc1Wave),   get(p::osc2Octave),
        get(p::osc2Freq),  get(p::osc2Wave),     get(p::oscSync),      get(p::fineTune),   get(p::mixOsc1),
        get(p::mixOsc2),   get(p::mixNoise),     get(p::cutoff),       get(p::resonance),  get(p::kbdTrack),
        get(p::envAmt),    get(p::attack),       get(p::decay),        get(p::sustain),    get(p::release),
        get(p::vcaMode),   get(p::volume),       get(p::voiceMode),    get(p::polyVoices), get(p::lfoRate),
        get(p::lfoWave),   get(p::lfoPitchAmt),  get(p::lfoCutoffAmt), get(p::lfoPwAmt),   get(p::pitchWheel),
        get(p::modWheel),  get(p::reverbMix),    get(p::reverbShock),  get(p::arpRate),    get(p::arpTriplet),
        get(p::arpMode),   get(p::arpDirection), get(p::arpOctSeq),    get(p::arpPlay),    get(p::arpHold),
        get(p::arpTap),    get(p::arpTie),       get(p::arpRest),      get(p::arpAccent),  get(p::hpfCutoff),
        get(p::attenuator)};
    bridge.owner = this;
}

gmz::EngineParams GrandmotherzProcessor::readParams() const noexcept
{
    const auto f = [](const std::atomic<float>* a) { return a->load(std::memory_order_relaxed); };
    const auto i = [&f](const std::atomic<float>* a) { return juce::roundToInt(f(a)); };
    gmz::EngineParams e;
    e.glide = f(raw.glide);
    e.legatoGlide = f(raw.legatoGlide) > 0.5f;
    e.osc1Octave = i(raw.osc1Octave);
    e.osc1Wave = i(raw.osc1Wave);
    e.osc2Octave = i(raw.osc2Octave);
    e.osc2Freq = f(raw.osc2Freq);
    e.osc2Wave = i(raw.osc2Wave);
    e.sync = f(raw.sync) > 0.5f;
    e.fineTune = f(raw.fineTune);
    e.mixOsc1 = f(raw.mixOsc1);
    e.mixOsc2 = f(raw.mixOsc2);
    e.mixNoise = f(raw.mixNoise);
    e.cutoffHz = f(raw.cutoff);
    e.resonance = f(raw.resonance);
    e.kbdTrack = i(raw.kbdTrack);
    e.envAmt = f(raw.envAmt);
    e.attack = f(raw.attack);
    e.decay = f(raw.decay);
    e.sustain = f(raw.sustain);
    e.release = f(raw.release);
    e.vcaMode = i(raw.vcaMode);
    e.voiceMode = i(raw.voiceMode) == 1 ? gmz::VoiceMode::poly : gmz::VoiceMode::mono;
    e.polyVoices = i(raw.polyVoices);
    e.lfoRateHz = f(raw.lfoRate);
    e.lfoWave = i(raw.lfoWave);
    e.lfoPitchAmt = f(raw.lfoPitchAmt);
    e.lfoCutoffAmt = f(raw.lfoCutoffAmt);
    e.lfoPwAmt = f(raw.lfoPwAmt);
    e.hpfHz = f(raw.hpfCutoff);
    e.attenuator = f(raw.attenuator);
    return e;
}

// Paramètres pitch_wheel et mod_wheel : ne s'imposent au moteur que s'ils ont bougé depuis le dernier bloc,
// pour ne pas écraser une valeur reçue en MIDI.
void GrandmotherzProcessor::readWheels() noexcept
{
    const float pw = raw.pitchWheel->load(std::memory_order_relaxed);
    const float mw = raw.modWheel->load(std::memory_order_relaxed);
    const int ch = midiSettings.channelOut;
    if (pw != lastPitchParam)
    {
        engine.setPitchWheel(pw);
        uiPitchWheel.store(pw, std::memory_order_relaxed);
        if (midiSettings.sendWheels)
            sendMidi(juce::MidiMessage::pitchWheel(
                         ch, juce::jlimit(0, 16383, 8192 + juce::roundToInt(pw * 8191.0f))),
                     0);
    }
    if (mw != lastModParam)
    {
        engine.setModWheel(mw);
        uiModWheel.store(mw, std::memory_order_relaxed);
        if (midiSettings.sendWheels)
            sendMidi(juce::MidiMessage::controllerEvent(ch, 1, juce::roundToInt(mw * 127.0f)), 0);
    }
    lastPitchParam = pw;
    lastModParam = mw;
}

// Paramètres de l'ARP / SEQ et boutons (un passage à « on » = un appui). TAP devient ACCENT en REC.
void GrandmotherzProcessor::readArp() noexcept
{
    const auto f = [](const std::atomic<float>* a) { return a->load(std::memory_order_relaxed); };
    const auto on = [&f](const std::atomic<float>* a) { return f(a) > 0.5f; };
    gmz::ArpSeqParams a;
    a.rate = f(raw.arpRate);
    a.triplet = on(raw.arpTriplet);
    a.mode = static_cast<gmz::ArpMode>(std::clamp(juce::roundToInt(f(raw.arpMode)), 0, 2));
    a.direction = static_cast<gmz::ArpDirection>(std::clamp(juce::roundToInt(f(raw.arpDirection)), 0, 2));
    a.octSeq = juce::roundToInt(f(raw.arpOctSeq));
    a.play = on(raw.arpPlay);
    a.hold = on(raw.arpHold);
    bridge.base = 0;
    arpSeq.setParams(a, bridge);

    const bool rec = a.mode == gmz::ArpMode::rec;
    const bool tap = on(raw.arpTap), tie = on(raw.arpTie), rest = on(raw.arpRest), acc = on(raw.arpAccent);
    if (tap && !tapWasOn)
    {
        if (rec)
            arpSeq.accent();
        else
            arpSeq.tapPress();
    }
    if (!tap && tapWasOn && !rec)
        arpSeq.tapRelease();
    if (tie && !tieWasOn)
        arpSeq.tie();
    if (rest && !restWasOn)
        arpSeq.rest();
    if (acc && !accentWasOn)
        arpSeq.accent();
    tapWasOn = tap;
    tieWasOn = tie;
    restWasOn = rest;
    accentWasOn = acc;
}

// Thread audio → state : copie des séquences quand elles ont changé (try-lock, réessai au bloc suivant).
void GrandmotherzProcessor::syncSequencesOut() noexcept
{
    if (arpSeq.revision() == publishedRevision)
        return;
    const juce::SpinLock::ScopedTryLockType lock(sequenceLock);
    if (!lock.isLocked())
        return;
    sharedSequences = arpSeq.sequences();
    publishedRevision = arpSeq.revision();
}

// State → thread audio : séquences rechargées par setStateInformation.
void GrandmotherzProcessor::syncSequencesIn() noexcept
{
    if (!sequencesToLoad.load(std::memory_order_acquire))
        return;
    const juce::SpinLock::ScopedTryLockType lock(sequenceLock);
    if (!lock.isLocked())
        return;
    arpSeq.setSequences(sharedSequences);
    publishedRevision = arpSeq.revision();
    sequencesToLoad.store(false, std::memory_order_release);
}

void GrandmotherzProcessor::ArpBridge::arpEvent(const gmz::ArpEvent& e, int offset) noexcept
{
    owner->renderTo(base + offset);
    const bool on = e.type == gmz::ArpEvent::Type::noteOn;
    if (on)
        owner->engine.noteOn(e.note, e.velocity);
    else
        owner->engine.noteOff(e.note);
    if (owner->midiSettings.sendNotes)
    {
        const int ch = owner->midiSettings.channelOut;
        owner->sendMidi(on ? juce::MidiMessage::noteOn(ch, e.note, juce::jlimit(0.0f, 1.0f, e.velocity))
                           : juce::MidiMessage::noteOff(ch, e.note),
                        owner->chunkStart + base + offset);
    }
}

void GrandmotherzProcessor::sendMidi(const juce::MidiMessage& m, int at) noexcept
{
    midiOut.addEvent(m, at); // capacité réservée dans prepareToPlay
}

// Horloge MIDI OUT : 24 impulsions par noire calées sur l'horloge de l'ARP / SEQ, Start / Stop à la mise en
// route et à l'arrêt de la lecture.
void GrandmotherzProcessor::sendClock(int start, int len) noexcept
{
    const auto mode = midiSettings.clockOut;
    const bool running = arpSeq.isRunning();
    if (mode == gmz::MidiClockOut::none)
    {
        clockWasRunning = running;
        return;
    }
    const double end = arpSeq.positionQuarters();
    const double begin = end - static_cast<double>(len) * arpSeq.tempoBpm() / 60.0 / preparedRate;
    if (running && !clockWasRunning)
    {
        if (mode == gmz::MidiClockOut::clockAndStartStop)
            sendMidi(juce::MidiMessage::midiStart(), start);
        nextClockTick = static_cast<long long>(std::ceil(std::max(0.0, begin) * 24.0 - 1.0e-9));
    }
    else if (!running && clockWasRunning && mode == gmz::MidiClockOut::clockAndStartStop)
    {
        sendMidi(juce::MidiMessage::midiStop(), start);
    }
    clockWasRunning = running;
    if (!running || end <= begin)
        return;
    // Saut de position (SPP, transport de l'hôte relocalisé) : on se recale sans rafale d'impulsions.
    const double tick = static_cast<double>(nextClockTick) / 24.0;
    if (tick < begin - 1.0 / 24.0 || tick > end + 1.0 / 24.0)
        nextClockTick = static_cast<long long>(std::ceil(begin * 24.0 - 1.0e-9));
    for (double t = static_cast<double>(nextClockTick) / 24.0; t <= end;
         t = static_cast<double>(++nextClockTick) / 24.0)
    {
        const int offset = juce::jlimit(0, len - 1, static_cast<int>((t - begin) / (end - begin) * len));
        sendMidi(juce::MidiMessage::midiClock(), start + offset);
    }
}

void GrandmotherzProcessor::renderTo(int at) noexcept
{
    if (renderBuffer != nullptr && at > renderPos)
    {
        const auto offset = static_cast<std::size_t>(renderPos * osFactor);
        engine.render(renderBuffer + offset, (at - renderPos) * osFactor, renderReverbIn + offset);
        renderPos = at;
    }
}

// --- Patch bay ---------------------------------------------------------------------------------------------
void GrandmotherzProcessor::publishPatch()
{
    const auto scope = patchFifo.write(1);
    if (scope.blockSize1 > 0)
        patchQueue[static_cast<std::size_t>(scope.startIndex1)] = patchMirror;
    // FIFO pleine (thread audio arrêté) : prepareToPlay recopiera patchMirror.
}

bool GrandmotherzProcessor::connect(gmz::Jack from, gmz::Jack to)
{
    const juce::ScopedLock lock(patchLock);
    if (!patchMirror.connect(from, to))
        return false;
    publishPatch();
    return true;
}

void GrandmotherzProcessor::disconnect(gmz::Jack from, gmz::Jack to)
{
    const juce::ScopedLock lock(patchLock);
    patchMirror.disconnect(from, to);
    publishPatch();
}

void GrandmotherzProcessor::unplug(gmz::In input)
{
    const juce::ScopedLock lock(patchLock);
    patchMirror.unplug(input);
    publishPatch();
}

void GrandmotherzProcessor::clearPatch()
{
    setPatch({});
}

void GrandmotherzProcessor::setPatch(const gmz::PatchBay& p)
{
    const juce::ScopedLock lock(patchLock);
    patchMirror = p;
    publishPatch();
}

gmz::PatchBay GrandmotherzProcessor::getPatch() const
{
    const juce::ScopedLock lock(patchLock);
    return patchMirror;
}

// Thread audio : la dernière topologie publiée gagne.
void GrandmotherzProcessor::drainPatch() noexcept
{
    const int ready = patchFifo.getNumReady();
    if (ready == 0)
        return;
    const auto scope = patchFifo.read(ready);
    const int last = scope.blockSize2 > 0 ? scope.startIndex2 + scope.blockSize2 - 1
                                          : scope.startIndex1 + scope.blockSize1 - 1;
    engine.setPatch(patchQueue[static_cast<std::size_t>(last)]);
}

// --- Réglages globaux --------------------------------------------------------------------------------------
void GrandmotherzProcessor::setGlobalSettings(const gmz::GlobalSettings& s)
{
    bool restart = false;
    {
        const juce::SpinLock::ScopedLockType lock(settingsLock);
        sharedSettings = s;
        settingsToLoad.store(true, std::memory_order_release);
        restart = s.oversampling != osFactor && oversampling != nullptr;
    }
    if (restart && preparedRate > 0.0)
    {
        suspendProcessing(true);
        prepareToPlay(preparedRate, preparedBlock);
        suspendProcessing(false);
        updateHostDisplay(ChangeDetails().withLatencyChanged(true));
    }
}

gmz::GlobalSettings GrandmotherzProcessor::getGlobalSettings() const
{
    const juce::SpinLock::ScopedLockType lock(settingsLock);
    return sharedSettings;
}

void GrandmotherzProcessor::applySettings(const gmz::GlobalSettings& s) noexcept
{
    engine.setSettings(s.engine);
    arpSeq.setSettings(s.arp);
    midiSettings = s.midi;
}

void GrandmotherzProcessor::syncSettingsIn() noexcept
{
    if (!settingsToLoad.load(std::memory_order_acquire))
        return;
    const juce::SpinLock::ScopedTryLockType lock(settingsLock);
    if (!lock.isLocked())
        return;
    applySettings(sharedSettings); // le suréchantillonnage, lui, attend prepareToPlay
    settingsToLoad.store(false, std::memory_order_release);
}

// --- Séquences et presets ---------------------------------------------------------------------------------
void GrandmotherzProcessor::loadSequences(const std::array<gmz::Sequence, gmz::ArpSeq::numSequences>& seqs)
{
    const juce::SpinLock::ScopedLockType lock(sequenceLock);
    sharedSequences = seqs;
    sequencesToLoad.store(true, std::memory_order_release);
}

juce::ValueTree GrandmotherzProcessor::capturePreset()
{
    juce::ValueTree tree("GRANDMOTHERZ_PRESET");
    juce::ValueTree params("PARAMS");
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*>(p))
            if (!gmz::params::isMomentary(withId->getParameterID()))
                params.setProperty(withId->getParameterID(), withId->convertFrom0to1(withId->getValue()),
                                   nullptr);
    tree.appendChild(params, nullptr);
    tree.appendChild(gmz::state::encodePatch(getPatch()), nullptr);
    {
        const juce::SpinLock::ScopedLockType lock(sequenceLock);
        tree.appendChild(gmz::state::encodeSequences(sharedSequences), nullptr);
    }
    return tree;
}

void GrandmotherzProcessor::applyPreset(const juce::ValueTree& preset)
{
    const auto params = preset.getChildWithName("PARAMS");
    const auto knobs = preset.getChildWithName("KNOBS");
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*>(p))
        {
            const juce::Identifier id(withId->getParameterID());
            float value = withId->getDefaultValue();
            if (knobs.hasProperty(id)) // position du knob : la course du paramètre suit celle du panneau
                value = juce::jlimit(0.0f, 1.0f, static_cast<float>(knobs.getProperty(id)));
            else if (params.hasProperty(id))
                value = withId->convertTo0to1(static_cast<float>(params.getProperty(id)));
            withId->setValueNotifyingHost(value);
        }
    const auto cables = preset.getChildWithName("CABLES");
    setPatch(cables.isValid() ? gmz::state::decodePatch(cables) : gmz::PatchBay{});
    const auto seqs = preset.getChildWithName("SEQUENCES");
    if (seqs.isValid())
        loadSequences(gmz::state::decodeSequences(seqs));
}

void GrandmotherzProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    preparedRate = sampleRate;
    preparedBlock = samplesPerBlock;
    const auto settings = getGlobalSettings();
    osFactor = settings.oversampling <= 2 ? 2 : (settings.oversampling <= 4 ? 4 : 8);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>>(
        2, static_cast<size_t>(osFactor == 2 ? 1 : (osFactor == 4 ? 2 : 3)),
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing(static_cast<size_t>(chunkSize));
    chunkBuffer.setSize(2, chunkSize);
    midiIn.ensureSize(8192);
    midiOut.ensureSize(8192);
    clockWasRunning = false;

    engine.prepare(sampleRate * osFactor);
    output.prepare(sampleRate);
    output.setMix(raw.reverbMix->load());
    output.setVolume(raw.volume->load());
    shockWasOn = raw.reverbShock->load() > 0.5f;
    applySettings(settings);
    settingsToLoad.store(false, std::memory_order_release);
    lastPitchParam = raw.pitchWheel->load();
    lastModParam = raw.modWheel->load();
    engine.setPitchWheel(lastPitchParam);
    engine.setModWheel(lastModParam);
    engine.setParams(readParams());
    {
        // Thread audio arrêté : la topologie de référence s'applique directement.
        const juce::ScopedLock lock(patchLock);
        patchFifo.reset();
        engine.setPatch(patchMirror);
    }
    arpSeq.prepare(sampleRate);
    arpSeq.setSettings(settings.arp);
    bridge.base = 0;
    arpSeq.reset(bridge);
    tapWasOn = raw.arpTap->load() > 0.5f;
    tieWasOn = raw.arpTie->load() > 0.5f;
    restWasOn = raw.arpRest->load() > 0.5f;
    accentWasOn = raw.arpAccent->load() > 0.5f;
    readArp();
    setLatencySamples(juce::roundToInt(oversampling->getLatencyInSamples()));
}

bool GrandmotherzProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

void GrandmotherzProcessor::handleMidi(const juce::MidiMessage& m, int at) noexcept
{
    // Horloge MIDI (pas de canal) : ARP / SEQ, selon MIDI CLOCK INPUT.
    if (m.isMidiClock())
        return arpSeq.midiClockTick();
    if (m.isMidiStart())
        return arpSeq.midiStart();
    if (m.isMidiContinue())
        return arpSeq.midiContinue();
    if (m.isMidiStop())
        return arpSeq.midiStop();
    if (m.isSongPositionPointer())
        return arpSeq.midiSongPosition(m.getSongPositionPointerMidiBeat());

    if (midiSettings.channelIn != 0 && m.getChannel() != midiSettings.channelIn)
        return; // autre canal

    // Les touches passent par l'ARP / SEQ (qui les rend telles quelles à l'arrêt).
    if (m.isNoteOn())
        arpSeq.keyOn(m.getNoteNumber(), m.getFloatVelocity(), bridge);
    else if (m.isNoteOff())
        arpSeq.keyOff(m.getNoteNumber(), bridge);
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        arpSeq.reset(bridge);
        engine.allNotesOff();
    }
    else if (m.isPitchWheel())
    {
        // 14 bits, centre 8192 : les deux butées donnent exactement ±1.
        const int v = m.getPitchWheelValue() - 8192;
        const float bend = static_cast<float>(v) / (v >= 0 ? 8191.0f : 8192.0f);
        engine.setPitchWheel(bend);
        uiPitchWheel.store(bend, std::memory_order_relaxed);
        if (midiSettings.sendWheels)
            sendMidi(juce::MidiMessage::pitchWheel(midiSettings.channelOut, m.getPitchWheelValue()), at);
    }
    else if (m.isController() && (m.getControllerNumber() == 1 || m.getControllerNumber() == 33))
    {
        // MOD : CC1 seul (0..127), affiné par CC33 (14 bits) s'il suit.
        if (m.getControllerNumber() == 1)
        {
            modMsb = m.getControllerValue();
            engine.setModWheel(static_cast<float>(modMsb) / 127.0f);
            uiModWheel.store(static_cast<float>(modMsb) / 127.0f, std::memory_order_relaxed);
        }
        else
        {
            engine.setModWheel(static_cast<float>(modMsb * 128 + m.getControllerValue()) / 16383.0f);
            uiModWheel.store(static_cast<float>(modMsb * 128 + m.getControllerValue()) / 16383.0f,
                             std::memory_order_relaxed);
        }
        if (midiSettings.sendWheels)
            sendMidi(juce::MidiMessage::controllerEvent(midiSettings.channelOut, m.getControllerNumber(),
                                                        m.getControllerValue()),
                     at);
    }
}

void GrandmotherzProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    if (oversampling == nullptr)
    {
        buffer.clear();
        midi.clear();
        return;
    }
    buffer.clear();
    // Les messages reçus sont lus depuis midiIn ; midi repart vers l'hôte avec MIDI OUT.
    midiIn.clear();
    midiIn.addEvents(midi, 0, -1, 0);
    midiOut.clear();
    syncSettingsIn();

    engine.setParams(readParams());
    readWheels();
    output.setMix(raw.reverbMix->load(std::memory_order_relaxed));
    output.setVolume(raw.volume->load(std::memory_order_relaxed));
    const bool shockOn = raw.reverbShock->load(std::memory_order_relaxed) > 0.5f;
    if (shockOn && !shockWasOn)
        output.shock();
    shockWasOn = shockOn;

    // Transport de l'hôte (synchro de l'ARP / SEQ) et séquences rechargées.
    gmz::HostTransport host;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            host.playing = position->getIsPlaying();
            host.bpm = position->getBpm().orFallback(120.0);
            host.ppq = position->getPpqPosition().orFallback(0.0);
        }
    arpSeq.setHost(host);
    syncSequencesIn();

    drainPatch();
    readArp(); // paramètres et boutons de l'ARP / SEQ, au début du bloc
    const auto mode = static_cast<gmz::ArpMode>(std::clamp(juce::roundToInt(raw.arpMode->load()), 0, 2));
    const auto& patch = engine.patch();

    // Par tranches de chunkSize échantillons au plus, coupées aux messages MIDI : MIDI à l'échantillon près,
    // l'ARP / SEQ fait sonner ses notes à leur position, entrées et sorties de l'ARP / SEQ et de la chaîne
    // de sortie échangées avec le moteur à chaque tranche.
    auto it = midiIn.cbegin();
    for (int pos = 0; pos < total;)
    {
        bridge.base = 0;
        chunkStart = pos;
        for (; it != midiIn.cend() && (*it).samplePosition <= pos; ++it)
            handleMidi((*it).getMessage(), pos);
        int len = std::min(chunkSize, total - pos);
        if (it != midiIn.cend())
            len = std::min(len, (*it).samplePosition - pos);

        chunkBuffer.clear();
        juce::dsp::AudioBlock<float> block(chunkBuffer.getArrayOfWritePointers(), 2,
                                           static_cast<size_t>(len));
        auto up = oversampling->processSamplesUp(block);
        renderBuffer = up.getChannelPointer(0);
        renderReverbIn = up.getChannelPointer(1);
        renderPos = 0;

        // ARP / SEQ : entrées patchées, accent sur KB VEL OUT, CLOCK OUT.
        gmz::ArpSeqCv cv;
        cv.clockIn = engine.globalInputVolts(gmz::In::clock);
        cv.onOff = engine.globalInputVolts(gmz::In::onOff);
        cv.reset = engine.globalInputVolts(gmz::In::reset);
        cv.clockInPatched = patch.isPatched(gmz::In::clock);
        cv.onOffPatched = patch.isPatched(gmz::In::onOff);
        arpSeq.setCv(cv);
        arpSeq.advance(len, bridge); // ses notes font déjà sonner le moteur jusqu'à leur position
        engine.setAccent(arpSeq.isRunning() && mode != gmz::ArpMode::arp,
                         arpSeq.accentLevel() * gmz::cal::arpAccentVolts);
        engine.setClockOutVolts(arpSeq.clockOutVolts());
        renderTo(len);
        renderBuffer = renderReverbIn = nullptr;

        oversampling->processSamplesDown(block);

        // Chaîne de sortie à la fréquence de base : reverb, MIX, VOLUME.
        const float* dry = chunkBuffer.getReadPointer(0);
        const float* rev = chunkBuffer.getReadPointer(1);
        gmz::OutputFrame frame;
        for (int n = 0; n < len; ++n)
        {
            frame = output.processSample(dry[n], rev[n]);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.setSample(ch, pos + n, frame.main);
        }
        engine.setOutputStageVolts(frame.reverbOut, frame.eurorackOut);
        sendClock(pos, len);
        pos += len;
    }
    // Messages au-delà du bloc (hôte fautif) : appliqués quand même, pour ne pas laisser de note collée.
    chunkStart = std::max(0, total - 1);
    for (; it != midiIn.cend(); ++it)
        handleMidi((*it).getMessage(), chunkStart);
    uiLfoLed.store(engine.outputVolts(gmz::Out::lfoWave) > 0.0f, std::memory_order_relaxed);
    uiArpLed.store(engine.outputVolts(gmz::Out::clock) > 1.0f, std::memory_order_relaxed);
    midi.swapWith(midiOut);
    syncSequencesOut();
}

juce::AudioProcessorEditor* GrandmotherzProcessor::createEditor()
{
    return new GrandmotherzEditor(*this);
}

void GrandmotherzProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    for (const char* child : {"SEQUENCES", "CABLES", "SETTINGS"})
        tree.removeChild(tree.getChildWithName(child), nullptr);
    {
        // Pas encore de bloc joué depuis le chargement : les séquences à charger sont déjà ici.
        const juce::SpinLock::ScopedLockType lock(sequenceLock);
        tree.appendChild(gmz::state::encodeSequences(sharedSequences), nullptr);
    }
    tree.appendChild(gmz::state::encodePatch(getPatch()), nullptr);
    tree.appendChild(gmz::state::encodeSettings(getGlobalSettings()), nullptr);
    tree.setProperty("preset", presets.currentName(), nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary(*xml, destData);
}

void GrandmotherzProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(state.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml(*xml);
    const auto seqs = tree.getChildWithName("SEQUENCES");
    if (seqs.isValid())
        loadSequences(gmz::state::decodeSequences(seqs));
    // Pas de câbles ou de réglages dans un ancien state : patch vide, réglages par défaut.
    const auto cables = tree.getChildWithName("CABLES");
    setPatch(cables.isValid() ? gmz::state::decodePatch(cables) : gmz::PatchBay{});
    setGlobalSettings(gmz::state::decodeSettings(tree.getChildWithName("SETTINGS")));
    presets.setCurrentName(tree.getProperty("preset", "Init").toString());
    for (const char* child : {"SEQUENCES", "CABLES", "SETTINGS"})
        tree.removeChild(tree.getChildWithName(child), nullptr);
    state.replaceState(tree);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GrandmotherzProcessor();
}
