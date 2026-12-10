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
- Validation macOS (10/12/2026, Apple Silicon, SDK macOS 27) sans aucune correction de code :
  - preset `debug` : build OK, plugins installés, `ctest` 10/10 ;
  - preset `tests` (`-Werror`) : build OK, `ctest` 10/10. Zéro warning dans le code du projet ; 3 warnings
    `-Wdeprecated-declarations` restent dans JUCE 8.0.15 (`juce_CGMetalLayerRenderer_mac.h`, stockage Metal
    « Managed » déprécié par macOS 27), hors de notre contrôle ;
  - `auval -v aumu Gmtz Rwps` : AU VALIDATION SUCCEEDED ;
  - pluginval niveau 5 sur `build/debug/.../VST3/Grandmotherz.vst3` : SUCCESS ;
  - capture `GmzRender --ui` : `renders/ui/panneau.png` (1200×580) et `panneau@2x.png`.

### À faire
- Chargement dans Ableton (validation manuelle par Gaby), puis merge de `phase-2-squelette` dans `main`.
- Écarts du panneau à corriger dans les phases UI : les modules sont des cadres vides (aucun bouton, sélecteur,
  jack ni sérigraphie) ; proportions différentes de la référence (modules hauts, bandeau fin) ; la rangée
  « REAR PANEL » n'existe pas sur la face avant de la référence ; molettes et boutons PLAY/HOLD/TAP à reprendre.
- Surveiller une version de JUCE qui corrige les dépréciations Metal de macOS 27.
