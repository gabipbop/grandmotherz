# Avancement

## Phase 1 — Spec : validée par Gaby le 10/12/2026
`docs/SPEC_GRANDMOTHERZ.md` (fidélité maximale, 2 molettes, réglages globaux 1.1.3, mode POLY, réplique du panneau
noir sans clavier).

## Phase 2 — Squelette : en cours (branche `phase-2-squelette`)

### Plan
- CMake + presets (debug, tests, asan, release), JUCE 8.0.15, Catch2 v3.8.1, codes `Gmtz` / `Rwps`.
- `gmz_core` (sans JUCE) : `DSP/Pitch.h` (1 V/oct), `Voices/VoiceAllocator` (MONO avec priorités et Multi Trig,
  POLY une voix par note). Tests : `PitchTests`, `VoiceAllocatorTests`.
- Plugin : processor qui reçoit le MIDI et sort du silence, paramètres `voice_mode`, `poly_voices`, `volume`,
  state XML ; éditeur redimensionnable avec le panneau noir en cadres (modules, bandeau, main gauche, rangée arrière).
- Outils : `GmzRender --ui`, `tools/pluginval.sh`. Tests processor (`GmzProcessorTests`).
- Critère : chargé dans Ableton, `auval -v aumu Gmtz Rwps` et pluginval niveau 5 OK.

### Fait
- Tests purs compilés et verts sous Linux (g++ 13, `-Werror`) : 9 cas, 35 assertions.

### À faire
- Build macOS, ctest, auval, pluginval 5, capture du panneau.
