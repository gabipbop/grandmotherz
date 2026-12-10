#include "Voices/VoiceAllocator.h"

#include <algorithm>

namespace gmz
{
void VoiceAllocator::configure(VoiceMode newMode, int numPolyVoices) noexcept
{
    const int n = std::clamp(numPolyVoices, 1, maxVoices);
    if (newMode == mode && n == numVoices)
        return;
    mode = newMode;
    numVoices = n;
    allNotesOff();
}

void VoiceAllocator::noteOn(int note, float velocity) noexcept
{
    if (note < 0 || note > 127)
        return;
    ++clock;
    if (mode == VoiceMode::mono)
    {
        monoNoteOn(note, velocity);
        return;
    }

    const int i = pickPolyVoice(note);
    auto& v = voices[static_cast<std::size_t>(i)];
    v.note = note;
    v.velocity = velocity;
    v.gate = true;
    v.silent = false;
    v.startedAt = clock;
    ++v.triggerCount;
    lastTriggered = i;
}

void VoiceAllocator::noteOff(int note) noexcept
{
    ++clock;
    if (mode == VoiceMode::mono)
    {
        monoNoteOff(note);
        return;
    }
    for (int i = 0; i < numVoices; ++i)
    {
        auto& v = voices[static_cast<std::size_t>(i)];
        if (v.gate && v.note == note)
        {
            v.gate = false;
            v.releasedAt = clock;
        }
    }
}

void VoiceAllocator::allNotesOff() noexcept
{
    ++clock;
    heldCount = 0;
    for (auto& v : voices)
    {
        if (v.gate)
            v.releasedAt = clock;
        v.gate = false;
    }
}

void VoiceAllocator::markSilent(int voiceIndex, bool isSilent) noexcept
{
    if (voiceIndex >= 0 && voiceIndex < maxVoices)
        voices[static_cast<std::size_t>(voiceIndex)].silent = isSilent;
}

int VoiceAllocator::pickPolyVoice(int note) const noexcept
{
    // 1. Même note déjà sur une voix (tenue ou en release) : on la réutilise.
    for (int i = 0; i < numVoices; ++i)
        if (voices[static_cast<std::size_t>(i)].note == note)
            return i;

    int best = -1;
    // 2. Voix silencieuse relâchée depuis le plus longtemps (une voix jamais utilisée a releasedAt = 0).
    for (int i = 0; i < numVoices; ++i)
    {
        const auto& v = voices[static_cast<std::size_t>(i)];
        if (!v.gate && v.silent &&
            (best < 0 || v.releasedAt < voices[static_cast<std::size_t>(best)].releasedAt))
            best = i;
    }
    if (best >= 0)
        return best;
    // 3. Voix en release depuis le plus longtemps.
    for (int i = 0; i < numVoices; ++i)
    {
        const auto& v = voices[static_cast<std::size_t>(i)];
        if (!v.gate && (best < 0 || v.releasedAt < voices[static_cast<std::size_t>(best)].releasedAt))
            best = i;
    }
    if (best >= 0)
        return best;
    // 4. Vol de la voix tenue la plus ancienne.
    best = 0;
    for (int i = 1; i < numVoices; ++i)
        if (voices[static_cast<std::size_t>(i)].startedAt < voices[static_cast<std::size_t>(best)].startedAt)
            best = i;
    return best;
}

int VoiceAllocator::monoSelect() const noexcept
{
    if (heldCount == 0)
        return -1;
    int best = heldCount - 1; // LAST
    if (priority == NotePriority::low || priority == NotePriority::high)
    {
        best = 0;
        for (int i = 1; i < heldCount; ++i)
        {
            const bool better =
                priority == NotePriority::low
                    ? held[static_cast<std::size_t>(i)].note < held[static_cast<std::size_t>(best)].note
                    : held[static_cast<std::size_t>(i)].note > held[static_cast<std::size_t>(best)].note;
            if (better)
                best = i;
        }
    }
    return best;
}

void VoiceAllocator::monoNoteOn(int note, float velocity) noexcept
{
    // Une note déjà tenue est déplacée en haut de la pile.
    int write = 0;
    for (int i = 0; i < heldCount; ++i)
        if (held[static_cast<std::size_t>(i)].note != note)
            held[static_cast<std::size_t>(write++)] = held[static_cast<std::size_t>(i)];
    heldCount = write;
    if (heldCount < static_cast<int>(held.size()))
        held[static_cast<std::size_t>(heldCount++)] = {note, velocity};

    auto& v = voices[0];
    const bool wasGated = v.gate;
    const int sel = monoSelect();
    const int newNote = held[static_cast<std::size_t>(sel)].note;
    const bool noteChanged = newNote != v.note;
    v.note = newNote;
    v.velocity = held[static_cast<std::size_t>(sel)].velocity;
    v.gate = true;
    v.silent = false;
    if (!wasGated || (multiTrig && noteChanged))
    {
        ++v.triggerCount;
        v.startedAt = clock;
    }
    lastTriggered = 0;
}

void VoiceAllocator::monoNoteOff(int note) noexcept
{
    int write = 0;
    for (int i = 0; i < heldCount; ++i)
        if (held[static_cast<std::size_t>(i)].note != note)
            held[static_cast<std::size_t>(write++)] = held[static_cast<std::size_t>(i)];
    heldCount = write;

    auto& v = voices[0];
    const int sel = monoSelect();
    if (sel < 0)
    {
        if (v.gate)
            v.releasedAt = clock;
        v.gate = false;
        return;
    }
    // Retour legato sur la note encore tenue (redéclenchement seulement en Multi Trig).
    const int newNote = held[static_cast<std::size_t>(sel)].note;
    if (newNote != v.note && multiTrig)
        ++v.triggerCount;
    v.note = newNote;
}
} // namespace gmz
