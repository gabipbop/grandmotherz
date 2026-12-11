#include "State.h"

#include <optional>

namespace gmz::state
{
namespace
{
juce::String jackName(Jack j)
{
    std::string_view name;
    switch (j.kind)
    {
    case Jack::Kind::output:
        name = outputNames[j.index];
        break;
    case Jack::Kind::input:
        name = inputNames[j.index];
        break;
    case Jack::Kind::mult:
        name = multNames[j.index];
        break;
    }
    return juce::String(name.data(), name.size());
}

std::optional<Jack> jackFromName(const juce::String& text)
{
    const auto find = [&text](const auto& names) -> int
    {
        for (std::size_t i = 0; i < names.size(); ++i)
            if (text == juce::String(names[i].data(), names[i].size()))
                return static_cast<int>(i);
        return -1;
    };
    if (const int i = find(outputNames); i >= 0)
        return Jack{Jack::Kind::output, static_cast<std::uint8_t>(i)};
    if (const int i = find(inputNames); i >= 0)
        return Jack{Jack::Kind::input, static_cast<std::uint8_t>(i)};
    if (const int i = find(multNames); i >= 0)
        return Jack::mult(i);
    return std::nullopt;
}
} // namespace

juce::String encodeSequence(const Sequence& seq)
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

Sequence decodeSequence(const juce::String& text)
{
    Sequence seq;
    for (const auto& token : juce::StringArray::fromTokens(text, " ", ""))
    {
        if (token.isEmpty() || seq.length >= Sequence::maxSteps)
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

juce::ValueTree encodeSequences(const std::array<Sequence, ArpSeq::numSequences>& seqs)
{
    juce::ValueTree tree("SEQUENCES");
    for (int i = 0; i < ArpSeq::numSequences; ++i)
        tree.setProperty("seq" + juce::String(i + 1), encodeSequence(seqs[static_cast<std::size_t>(i)]),
                         nullptr);
    return tree;
}

std::array<Sequence, ArpSeq::numSequences> decodeSequences(const juce::ValueTree& tree)
{
    std::array<Sequence, ArpSeq::numSequences> seqs{};
    for (int i = 0; i < ArpSeq::numSequences; ++i)
        seqs[static_cast<std::size_t>(i)] =
            decodeSequence(tree.getProperty("seq" + juce::String(i + 1)).toString());
    return seqs;
}

juce::ValueTree encodePatch(const PatchBay& bay)
{
    juce::ValueTree cables("CABLES");
    const auto add = [&cables](Jack from, Jack to)
    {
        juce::ValueTree c("CABLE");
        c.setProperty("from", jackName(from), nullptr);
        c.setProperty("to", jackName(to), nullptr);
        cables.appendChild(c, nullptr);
    };
    for (int m = 0; m < numMults; ++m)
        for (int o = 0; o < numOutputs; ++o)
            if ((bay.multInputs(m) >> o) & 1u)
                add(Jack::of(static_cast<Out>(o)), Jack::mult(m));
    for (int i = 0; i < numInputs; ++i)
    {
        const auto in = static_cast<In>(i);
        const auto src = bay.source(in);
        if (src == PatchBay::none)
            continue;
        add(src < PatchBay::firstMult ? Jack::of(static_cast<Out>(src))
                                      : Jack::mult(src - PatchBay::firstMult),
            Jack::of(in));
    }
    return cables;
}

PatchBay decodePatch(const juce::ValueTree& cables)
{
    PatchBay bay;
    for (const auto& c : cables)
    {
        const auto from = jackFromName(c.getProperty("from").toString());
        const auto to = jackFromName(c.getProperty("to").toString());
        if (from && to)
            bay.connect(*from, *to); // un câble impossible (preset abîmé) est ignoré
    }
    return bay;
}

namespace
{
// Table des réglages : nom stable ↔ champ. Un seul endroit pour l'écriture et la lecture.
template <typename Visitor> void visitSettings(GlobalSettings& s, Visitor&& v)
{
    auto& e = s.engine;
    auto& a = s.arp;
    auto& m = s.midi;
    v.choice("note_priority", e.priority, 0, 2);
    v.flag("multi_trig", e.multiTrig);
    v.number("osc2_range_semitones", e.osc2RangeSemitones, 0.0f, 18.0f);
    v.number("pitch_bend_semitones", e.pitchBendSemitones, 0.0f, 12.0f);
    v.flag("kb_vel_unipolar", e.kbVelUnipolar);
    v.flag("kb_out_unipolar", e.kbOutUnipolar);
    v.flag("local", e.local);
    v.choice("glide_type", e.voice.glideType, 0, 2);
    v.flag("gated_glide", e.voice.gatedGlide);
    v.flag("multi_trig_slow", e.voice.multiTrigSlow);
    v.number("pitch_variance_cents", e.voice.pitchVarianceCents, 0.0f, 40.0f);
    v.flag("drift", e.voice.drift);
    v.number("swing", a.swing, 0.5f, 0.75f);
    v.flag("seq_repeat_ends", a.repeatEnds);
    v.flag("seq_defer_change", a.deferSequenceChange);
    v.flag("seq_key_reset", a.keyReset);
    v.flag("seq_transpose_immediate", a.transposeImmediate);
    v.flag("seq_transpose_middle_c", a.transposeFromMiddleC);
    v.integer("clock_in_ppqn", a.clockInPpqn, 1, 48);
    v.choice("clock_in_mode", a.clockInMode, 0, 1);
    v.integer("clock_out_ppqn", a.clockOutPpqn, 1, 48);
    v.flag("clock_out_always", a.clockOutAlways);
    v.choice("midi_clock_in", a.midiClockIn, 0, 2);
    v.flag("midi_song_position", a.midiSongPosition);
    v.integer("midi_channel_in", m.channelIn, 0, 16);
    v.integer("midi_channel_out", m.channelOut, 1, 16);
    v.choice("midi_clock_out", m.clockOut, 0, 2);
    v.flag("midi_send_notes", m.sendNotes);
    v.flag("midi_send_wheels", m.sendWheels);
    v.integer("oversampling", s.oversampling, 2, 8);
}

struct Writer
{
    juce::ValueTree& tree;
    void flag(const char* id, bool& f) { tree.setProperty(id, f, nullptr); }
    void number(const char* id, float& x, float, float) { tree.setProperty(id, x, nullptr); }
    void integer(const char* id, int& x, int, int) { tree.setProperty(id, x, nullptr); }
    template <typename E> void choice(const char* id, E& x, int, int)
    {
        tree.setProperty(id, static_cast<int>(x), nullptr);
    }
};

struct Reader
{
    const juce::ValueTree& tree;
    void flag(const char* id, bool& f)
    {
        if (tree.hasProperty(id))
            f = static_cast<bool>(tree.getProperty(id));
    }
    void number(const char* id, float& x, float lo, float hi)
    {
        if (tree.hasProperty(id))
            x = juce::jlimit(lo, hi, static_cast<float>(tree.getProperty(id)));
    }
    void integer(const char* id, int& x, int lo, int hi)
    {
        if (tree.hasProperty(id))
            x = juce::jlimit(lo, hi, static_cast<int>(tree.getProperty(id)));
    }
    template <typename E> void choice(const char* id, E& x, int lo, int hi)
    {
        if (tree.hasProperty(id))
            x = static_cast<E>(juce::jlimit(lo, hi, static_cast<int>(tree.getProperty(id))));
    }
};
} // namespace

juce::ValueTree encodeSettings(const GlobalSettings& s)
{
    juce::ValueTree tree("SETTINGS");
    auto copy = s;
    visitSettings(copy, Writer{tree});
    return tree;
}

GlobalSettings decodeSettings(const juce::ValueTree& tree)
{
    GlobalSettings s;
    visitSettings(s, Reader{tree});
    // Suréchantillonnage : ×2, ×4 ou ×8 seulement.
    s.oversampling = s.oversampling <= 2 ? 2 : (s.oversampling <= 4 ? 4 : 8);
    return s;
}
} // namespace gmz::state
