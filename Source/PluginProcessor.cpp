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
    raw = {get(p::glide),    get(p::legatoGlide), get(p::osc1Octave), get(p::osc1Wave),  get(p::osc2Octave),
           get(p::osc2Freq), get(p::osc2Wave),    get(p::oscSync),    get(p::fineTune),  get(p::mixOsc1),
           get(p::mixOsc2),  get(p::mixNoise),    get(p::cutoff),     get(p::resonance), get(p::kbdTrack),
           get(p::envAmt),   get(p::attack),      get(p::decay),      get(p::sustain),   get(p::release),
           get(p::vcaMode),  get(p::volume),      get(p::voiceMode),  get(p::polyVoices)};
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
    e.volume = f(raw.volume);
    e.voiceMode = i(raw.voiceMode) == 1 ? gmz::VoiceMode::poly : gmz::VoiceMode::mono;
    e.polyVoices = i(raw.polyVoices);
    return e;
}

void GrandmotherzProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    maxBlock = std::max(1, samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>>(
        1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing(static_cast<size_t>(maxBlock));
    mono.setSize(1, maxBlock);

    engine.prepare(sampleRate * oversamplingFactor);
    engine.setSettings({});
    engine.setParams(readParams());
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
    if (m.isNoteOn())
        engine.noteOn(m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        engine.noteOff(m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        engine.allNotesOff();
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

    // Par tranches de maxBlock (au cas où l'hôte enverrait plus que prévu), MIDI à l'échantillon près.
    for (int start = 0; start < total; start += maxBlock)
    {
        const int len = std::min(maxBlock, total - start);
        mono.clear();
        juce::dsp::AudioBlock<float> base(mono.getArrayOfWritePointers(), 1, static_cast<size_t>(len));
        auto up = oversampling->processSamplesUp(base);
        float* os = up.getChannelPointer(0);

        int pos = 0;
        for (auto it = midi.findNextSamplePosition(start); it != midi.cend(); ++it)
        {
            const auto meta = *it;
            if (meta.samplePosition >= start + len)
                break;
            const int at = meta.samplePosition - start;
            if (at > pos)
                engine.render(os + pos * oversamplingFactor, (at - pos) * oversamplingFactor);
            pos = std::max(pos, at);
            handleMidi(meta.getMessage());
        }
        if (pos < len)
            engine.render(os + pos * oversamplingFactor, (len - pos) * oversamplingFactor);

        oversampling->processSamplesDown(base);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            buffer.copyFrom(ch, start, mono, 0, 0, len);
    }
}

juce::AudioProcessorEditor* GrandmotherzProcessor::createEditor()
{
    return new GrandmotherzEditor(*this);
}

void GrandmotherzProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void GrandmotherzProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(state.state.getType()))
            state.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GrandmotherzProcessor();
}
