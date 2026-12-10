#include "Voices/VoiceAllocator.h"

#include <catch2/catch_test_macros.hpp>

using namespace gmz;

TEST_CASE("MONO, priorité LAST : la dernière note joue, retour legato sur la précédente", "[voices][mono]")
{
    VoiceAllocator a;
    a.noteOn(60, 1.0f);
    REQUIRE(a.voice(0).note == 60);
    REQUIRE(a.voice(0).gate);
    REQUIRE(a.voice(0).triggerCount == 1);

    a.noteOn(64, 1.0f);
    REQUIRE(a.voice(0).note == 64);
    REQUIRE(a.voice(0).triggerCount == 1); // legato : pas de redéclenchement

    a.noteOff(64);
    REQUIRE(a.voice(0).note == 60);
    REQUIRE(a.voice(0).gate);

    a.noteOff(60);
    REQUIRE_FALSE(a.voice(0).gate);
    REQUIRE(a.voice(0).note == 60); // la note reste pour la release

    a.noteOn(62, 1.0f);
    REQUIRE(a.voice(0).triggerCount == 2);
}

TEST_CASE("MONO, priorités LOW et HIGH", "[voices][mono]")
{
    VoiceAllocator a;
    a.setPriority(NotePriority::low);
    a.noteOn(64, 1.0f);
    a.noteOn(60, 1.0f);
    a.noteOn(67, 1.0f);
    REQUIRE(a.voice(0).note == 60);

    VoiceAllocator b;
    b.setPriority(NotePriority::high);
    b.noteOn(64, 1.0f);
    b.noteOn(67, 1.0f);
    b.noteOn(60, 1.0f);
    REQUIRE(b.voice(0).note == 67);
    b.noteOff(67);
    REQUIRE(b.voice(0).note == 64);
}

TEST_CASE("MONO, Multi Trig : chaque changement de note redéclenche", "[voices][mono]")
{
    VoiceAllocator a;
    a.setMultiTrig(true);
    a.noteOn(60, 1.0f);
    a.noteOn(64, 1.0f);
    REQUIRE(a.voice(0).triggerCount == 2);
    a.noteOff(64);
    REQUIRE(a.voice(0).triggerCount == 3);
}

TEST_CASE("POLY : une voix par note, même note = même voix", "[voices][poly]")
{
    VoiceAllocator a;
    a.configure(VoiceMode::poly, 4);
    a.noteOn(60, 1.0f);
    a.noteOn(64, 1.0f);
    a.noteOn(67, 1.0f);
    int voicesUsed = 0;
    for (int i = 0; i < 4; ++i)
        if (a.voice(i).gate)
            ++voicesUsed;
    REQUIRE(voicesUsed == 3);

    const int v64 = a.lastTriggeredVoice() == 2 ? 1 : -1;
    REQUIRE(v64 == 1);
    a.noteOff(64);
    REQUIRE_FALSE(a.voice(1).gate);
    a.noteOn(64, 0.5f);
    REQUIRE(a.lastTriggeredVoice() == 1);
    REQUIRE(a.voice(1).triggerCount == 2);
}

TEST_CASE("POLY : préfère une voix silencieuse, puis la plus vieille release, puis vole la plus ancienne",
          "[voices][poly]")
{
    VoiceAllocator a;
    a.configure(VoiceMode::poly, 2);
    a.noteOn(60, 1.0f); // voix 0
    a.noteOn(62, 1.0f); // voix 1
    a.noteOff(60);
    a.noteOff(62);
    a.markSilent(1, true); // la voix 1 a fini sa release, la 0 sonne encore
    a.noteOn(65, 1.0f);
    REQUIRE(a.lastTriggeredVoice() == 1);

    a.noteOn(67, 1.0f); // seule la voix 0 est relâchée
    REQUIRE(a.lastTriggeredVoice() == 0);

    a.noteOn(69, 1.0f); // tout est tenu : vol de la plus ancienne (65 sur la voix 1)
    REQUIRE(a.lastTriggeredVoice() == 1);
    REQUIRE(a.voice(1).note == 69);
}

TEST_CASE("Changer de mode coupe toutes les notes", "[voices]")
{
    VoiceAllocator a;
    a.noteOn(60, 1.0f);
    a.configure(VoiceMode::poly, 6);
    REQUIRE_FALSE(a.voice(0).gate);
    REQUIRE(a.activeVoiceCount() == 6);
}
