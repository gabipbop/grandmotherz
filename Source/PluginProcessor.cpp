#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"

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
    if (pw != lastPitchParam)
        engine.setPitchWheel(pw);
    if (mw != lastModParam)
        engine.setModWheel(mw);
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
    if (e.type == gmz::ArpEvent::Type::noteOn)
        owner->engine.noteOn(e.note, e.velocity);
    else
        owner->engine.noteOff(e.note);
}

void GrandmotherzProcessor::renderTo(int at) noexcept
{
    if (renderBuffer != nullptr && at > renderPos)
    {
        const auto offset = static_cast<std::size_t>(renderPos * oversamplingFactor);
        engine.render(renderBuffer + offset, (at - renderPos) * oversamplingFactor, renderReverbIn + offset);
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

void GrandmotherzProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>>(
        2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing(static_cast<size_t>(chunkSize));
    chunkBuffer.setSize(2, chunkSize);

    engine.prepare(sampleRate * oversamplingFactor);
    output.prepare(sampleRate);
    output.setMix(raw.reverbMix->load());
    output.setVolume(raw.volume->load());
    shockWasOn = raw.reverbShock->load() > 0.5f;
    engine.setSettings({});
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

void GrandmotherzProcessor::handleMidi(const juce::MidiMessage& m) noexcept
{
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
        engine.setPitchWheel(static_cast<float>(v) / (v >= 0 ? 8191.0f : 8192.0f));
    }
    else if (m.isController() && m.getControllerNumber() == 1)
    {
        // MOD : CC1 seul (0..127), affiné par CC33 (14 bits) s'il suit.
        modMsb = m.getControllerValue();
        engine.setModWheel(static_cast<float>(modMsb) / 127.0f);
    }
    else if (m.isController() && m.getControllerNumber() == 33)
    {
        engine.setModWheel(static_cast<float>(modMsb * 128 + m.getControllerValue()) / 16383.0f);
    }
}

void GrandmotherzProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    if (oversampling == nullptr)
    {
        buffer.clear();
        return;
    }
    buffer.clear();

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
    auto it = midi.cbegin();
    for (int pos = 0; pos < total;)
    {
        bridge.base = 0;
        for (; it != midi.cend() && (*it).samplePosition <= pos; ++it)
            handleMidi((*it).getMessage());
        int len = std::min(chunkSize, total - pos);
        if (it != midi.cend())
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
        pos += len;
    }
    // Messages au-delà du bloc (hôte fautif) : appliqués quand même, pour ne pas laisser de note collée.
    for (; it != midi.cend(); ++it)
        handleMidi((*it).getMessage());
    syncSequencesOut();
}

juce::AudioProcessorEditor* GrandmotherzProcessor::createEditor()
{
    return new GrandmotherzEditor(*this);
}

namespace
{
// Une séquence en texte : « note:flags » par pas, flags = r (rest), t (tie), a (accent), l (legato).
juce::String encodeSequence(const gmz::Sequence& seq)
{
    juce::StringArray steps;
    for (int i = 0; i < seq.length; ++i)
    {
        const auto& st = seq.steps[static_cast<std::size_t>(i)];
        juce::String flags;
        flags << (st.rest ? "r" : "") << (st.tie ? "t" : "") << (st.accent ? "a" : "")
              << (st.legato ? "l" : "");
        steps.add(juce::String(st.note) + ":" + flags);
    }
    return steps.joinIntoString(" ");
}

gmz::Sequence decodeSequence(const juce::String& text)
{
    gmz::Sequence seq;
    for (const auto& token : juce::StringArray::fromTokens(text, " ", ""))
    {
        if (token.isEmpty() || seq.length >= gmz::Sequence::maxSteps)
            continue;
        auto& st = seq.steps[static_cast<std::size_t>(seq.length++)];
        st.note = juce::jlimit(0, 127, token.upToFirstOccurrenceOf(":", false, false).getIntValue());
        const auto flags = token.fromFirstOccurrenceOf(":", false, false);
        st.rest = flags.containsChar('r');
        st.tie = flags.containsChar('t');
        st.accent = flags.containsChar('a');
        st.legato = flags.containsChar('l');
    }
    return seq;
}

// Câbles en texte : noms stables des jacks (PatchBay.h).
juce::String jackName(gmz::Jack j)
{
    const auto name = [&]
    {
        switch (j.kind)
        {
        case gmz::Jack::Kind::output:
            return gmz::outputNames[j.index];
        case gmz::Jack::Kind::input:
            return gmz::inputNames[j.index];
        case gmz::Jack::Kind::mult:
            return gmz::multNames[j.index];
        }
        return std::string_view{};
    }();
    return juce::String(name.data(), name.size());
}

std::optional<gmz::Jack> jackFromName(const juce::String& text)
{
    const auto find = [&text](const auto& names) -> int
    {
        for (std::size_t i = 0; i < names.size(); ++i)
            if (text == juce::String(names[i].data(), names[i].size()))
                return static_cast<int>(i);
        return -1;
    };
    if (const int i = find(gmz::outputNames); i >= 0)
        return gmz::Jack{gmz::Jack::Kind::output, static_cast<std::uint8_t>(i)};
    if (const int i = find(gmz::inputNames); i >= 0)
        return gmz::Jack{gmz::Jack::Kind::input, static_cast<std::uint8_t>(i)};
    if (const int i = find(gmz::multNames); i >= 0)
        return gmz::Jack::mult(i);
    return std::nullopt;
}

juce::ValueTree encodePatch(const gmz::PatchBay& bay)
{
    juce::ValueTree cables("CABLES");
    const auto add = [&cables](gmz::Jack from, gmz::Jack to)
    {
        juce::ValueTree c("CABLE");
        c.setProperty("from", jackName(from), nullptr);
        c.setProperty("to", jackName(to), nullptr);
        cables.appendChild(c, nullptr);
    };
    for (int m = 0; m < gmz::numMults; ++m)
        for (int o = 0; o < gmz::numOutputs; ++o)
            if ((bay.multInputs(m) >> o) & 1u)
                add(gmz::Jack::of(static_cast<gmz::Out>(o)), gmz::Jack::mult(m));
    for (int i = 0; i < gmz::numInputs; ++i)
    {
        const auto in = static_cast<gmz::In>(i);
        const auto src = bay.source(in);
        if (src == gmz::PatchBay::none)
            continue;
        add(src < gmz::PatchBay::firstMult ? gmz::Jack::of(static_cast<gmz::Out>(src))
                                           : gmz::Jack::mult(src - gmz::PatchBay::firstMult),
            gmz::Jack::of(in));
    }
    return cables;
}

gmz::PatchBay decodePatch(const juce::ValueTree& cables)
{
    gmz::PatchBay bay;
    for (const auto& c : cables)
    {
        const auto from = jackFromName(c.getProperty("from").toString());
        const auto to = jackFromName(c.getProperty("to").toString());
        if (from && to)
            bay.connect(*from, *to); // un câble impossible (preset abîmé) est ignoré
    }
    return bay;
}
} // namespace

void GrandmotherzProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    juce::ValueTree seqs("SEQUENCES");
    {
        const juce::SpinLock::ScopedLockType lock(sequenceLock);
        // Pas encore de bloc joué depuis le chargement : les séquences à charger sont déjà ici.
        for (int i = 0; i < gmz::ArpSeq::numSequences; ++i)
            seqs.setProperty("seq" + juce::String(i + 1),
                             encodeSequence(sharedSequences[static_cast<std::size_t>(i)]), nullptr);
    }
    tree.removeChild(tree.getChildWithName("SEQUENCES"), nullptr);
    tree.appendChild(seqs, nullptr);
    tree.removeChild(tree.getChildWithName("CABLES"), nullptr);
    tree.appendChild(encodePatch(getPatch()), nullptr);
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
    {
        const juce::SpinLock::ScopedLockType lock(sequenceLock);
        for (int i = 0; i < gmz::ArpSeq::numSequences; ++i)
            sharedSequences[static_cast<std::size_t>(i)] =
                decodeSequence(seqs.getProperty("seq" + juce::String(i + 1)).toString());
        sequencesToLoad.store(true, std::memory_order_release);
        tree.removeChild(seqs, nullptr);
    }
    // Pas de câbles dans un ancien state : patch vide (le son par défaut, normalisations seules).
    const auto cables = tree.getChildWithName("CABLES");
    setPatch(cables.isValid() ? decodePatch(cables) : gmz::PatchBay{});
    tree.removeChild(cables, nullptr);
    state.replaceState(tree);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GrandmotherzProcessor();
}
