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
        get(p::glide),    get(p::legatoGlide),  get(p::osc1Octave),   get(p::osc1Wave),   get(p::osc2Octave),
        get(p::osc2Freq), get(p::osc2Wave),     get(p::oscSync),      get(p::fineTune),   get(p::mixOsc1),
        get(p::mixOsc2),  get(p::mixNoise),     get(p::cutoff),       get(p::resonance),  get(p::kbdTrack),
        get(p::envAmt),   get(p::attack),       get(p::decay),        get(p::sustain),    get(p::release),
        get(p::vcaMode),  get(p::volume),       get(p::voiceMode),    get(p::polyVoices), get(p::lfoRate),
        get(p::lfoWave),  get(p::lfoPitchAmt),  get(p::lfoCutoffAmt), get(p::lfoPwAmt),   get(p::pitchWheel),
        get(p::modWheel), get(p::reverbMix),    get(p::reverbShock),  get(p::arpRate),    get(p::arpTriplet),
        get(p::arpMode),  get(p::arpDirection), get(p::arpOctSeq),    get(p::arpPlay),    get(p::arpHold),
        get(p::arpTap),   get(p::arpTie),       get(p::arpRest),      get(p::arpAccent)};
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

// KB VEL OUT : enveloppe d'accent pendant la lecture du séquenceur, sinon vélocité de la dernière note.
void GrandmotherzProcessor::updateKbVelOut() noexcept
{
    if (engine.getCables().cutoffIn != gmz::CvSource::kbVelOut)
        return;
    const auto mode = static_cast<int>(std::lround(raw.arpMode->load(std::memory_order_relaxed)));
    const bool sequencer = arpSeq.isRunning() && mode != 0;
    engine.setKbVelOutVolts(sequencer ? arpSeq.accentLevel() * gmz::cal::arpAccentVolts
                                      : engine.kbVelOutVolts(engine.allocator().lastTriggeredVoice()));
}

void GrandmotherzProcessor::renderTo(int at) noexcept
{
    if (renderBuffer != nullptr && at > renderPos)
    {
        engine.render(renderBuffer + renderPos * oversamplingFactor, (at - renderPos) * oversamplingFactor);
        renderPos = at;
    }
}

void GrandmotherzProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    maxBlock = std::max(1, samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>>(
        1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing(static_cast<size_t>(maxBlock));
    mono.setSize(1, maxBlock);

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

    // Par tranches de maxBlock (au cas où l'hôte enverrait plus que prévu), MIDI à l'échantillon près.
    for (int start = 0; start < total; start += maxBlock)
    {
        const int len = std::min(maxBlock, total - start);
        mono.clear();
        juce::dsp::AudioBlock<float> base(mono.getArrayOfWritePointers(), 1, static_cast<size_t>(len));
        auto up = oversampling->processSamplesUp(base);
        float* os = up.getChannelPointer(0);

        renderBuffer = os;
        renderPos = 0;
        if (start == 0)
            readArp(); // paramètres et boutons de l'ARP / SEQ, au début du bloc

        // L'ARP / SEQ avance jusqu'à chaque message MIDI ; ses notes font sonner le moteur à leur position.
        // Par pas de 16 échantillons au plus, pour que KB VEL OUT (enveloppe d'accent) suive finement.
        const auto advanceTo = [this](int at)
        {
            while (at > renderPos)
            {
                const int step = std::min(at - renderPos, 16);
                bridge.base = renderPos;
                arpSeq.advance(step, bridge);
                updateKbVelOut();
                renderTo(bridge.base + step);
            }
        };
        for (auto it = midi.findNextSamplePosition(start); it != midi.cend(); ++it)
        {
            const auto meta = *it;
            if (meta.samplePosition >= start + len)
                break;
            advanceTo(meta.samplePosition - start);
            bridge.base = renderPos;
            handleMidi(meta.getMessage());
        }
        advanceTo(len);
        renderBuffer = nullptr;

        oversampling->processSamplesDown(base);

        // Chaîne de sortie à la fréquence de base : reverb, MIX, VOLUME.
        float* m = mono.getWritePointer(0);
        for (int n = 0; n < len; ++n)
            m[n] = output.processSample(m[n]).main;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            buffer.copyFrom(ch, start, mono, 0, 0, len);
    }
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
    state.replaceState(tree);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GrandmotherzProcessor();
}
