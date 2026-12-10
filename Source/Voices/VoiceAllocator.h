#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Répartition des notes MIDI sur les voix (§3 et §3.5 de la spec).
//  - MONO : une seule voix, pile de notes avec priorité LAST / LOW / HIGH, legato sans redéclenchement
//           (sauf Multi Trig), retour sur la note encore tenue quand on relâche la note jouée.
//  - POLY : une voix par note. Même note rejouée = même voix ; sinon voix silencieuse la plus ancienne,
//           puis voix relâchée depuis le plus longtemps, puis voix tenue la plus ancienne (vol).
// Logique pure, sans allocation : appelée depuis le thread audio.
namespace gmz
{
enum class VoiceMode
{
    mono,
    poly
};

enum class NotePriority
{
    last,
    low,
    high
};

struct VoiceState
{
    int note = -1;             // note jouée (-1 = jamais utilisée)
    float velocity = 0.0f;     // 0..1
    bool gate = false;         // touche tenue
    bool silent = true;        // signalé par le moteur quand la release est finie
    uint32_t triggerCount = 0; // incrémenté à chaque (re)déclenchement de l'enveloppe
    uint64_t startedAt = 0;    // horodatage logique du dernier noteOn
    uint64_t releasedAt = 0;   // horodatage logique du dernier noteOff
};

class VoiceAllocator
{
public:
    static constexpr int maxVoices = 8;

    void configure(VoiceMode newMode, int numPolyVoices) noexcept;
    void setPriority(NotePriority p) noexcept { priority = p; }
    void setMultiTrig(bool on) noexcept { multiTrig = on; }

    void noteOn(int note, float velocity) noexcept;
    void noteOff(int note) noexcept;
    void allNotesOff() noexcept;
    void markSilent(int voiceIndex, bool isSilent) noexcept;

    VoiceMode getMode() const noexcept { return mode; }
    int activeVoiceCount() const noexcept { return mode == VoiceMode::mono ? 1 : numVoices; }
    const VoiceState& voice(int index) const noexcept { return voices[static_cast<std::size_t>(index)]; }
    int lastTriggeredVoice() const noexcept { return lastTriggered; }

private:
    // Pile des notes tenues (MONO), dans l'ordre d'appui.
    struct Held
    {
        int note;
        float velocity;
    };

    void monoNoteOn(int note, float velocity) noexcept;
    void monoNoteOff(int note) noexcept;
    int monoSelect() const noexcept; // index dans held, -1 si vide
    int pickPolyVoice(int note) const noexcept;

    VoiceMode mode = VoiceMode::mono;
    NotePriority priority = NotePriority::last;
    bool multiTrig = false;
    int numVoices = 1;
    int lastTriggered = 0;
    uint64_t clock = 0;

    std::array<VoiceState, maxVoices> voices{};
    std::array<Held, 128> held{};
    int heldCount = 0;
};
} // namespace gmz
