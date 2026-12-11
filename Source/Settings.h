#pragma once

#include "Engine/Engine.h"
#include "Sequencer/ArpSeq.h"

// Réglages globaux du firmware 1.1.3 (§14), plus drift et suréchantillonnage : sauvés dans le state du
// plugin, jamais dans les presets (comme sur le hardware, ils ne changent pas avec le son).
namespace gmz
{
// MIDI CLOCK OUTPUT du firmware.
enum class MidiClockOut
{
    clockAndStartStop,
    clockOnly,
    none
};

struct MidiSettings
{
    int channelIn = 0;  // 0 = tous les canaux, sinon 1..16
    int channelOut = 1; // 1..16
    MidiClockOut clockOut = MidiClockOut::clockAndStartStop;
    bool sendNotes = true;  // notes jouées (clavier, ARP / SEQ) sur MIDI OUT
    bool sendWheels = true; // molettes PITCH et MOD sur MIDI OUT
};

struct GlobalSettings
{
    EngineSettings engine;
    ArpSeqSettings arp;
    MidiSettings midi;
#if defined(_WIN32)
    int oversampling = 2; // 2, 4 ou 8 ; ×2 par défaut sous Windows (PC modestes)
#else
    int oversampling = 4; // 2, 4 ou 8
#endif
};
} // namespace gmz
