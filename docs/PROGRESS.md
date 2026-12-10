# Avancement

## Phase 1 — Spec : validée par Gaby le 10/12/2026
`docs/SPEC_GRANDMOTHERZ.md` (fidélité maximale, 2 molettes, réglages globaux 1.1.3, mode POLY, réplique du panneau
noir sans clavier).

## Phase 2 — Squelette : validée par Gaby le 10/12/2026 (chargé dans Ableton), mergée dans `main`, tag `v0.2.0`
Build macOS, `ctest`, `auval`, pluginval 5 et capture du panneau OK. Panneau assombri (#0a0a0a) à la demande de Gaby.

## Phase 3 — Voix : validée par Gaby le 10/12/2026 (checkpoint d'écoute), mergée dans `main`, tag `v0.3.0`

### Plan
- `gmz_core` : `Calibration.h`, `DSP/` (Utilities, Glide, Vco, Mixer, Ladder porté de TORO, Adsr repris de TORO),
  `Engine/` (Voice, Engine). Tests d'abord : `DspTests`, `EngineTests`.
- Plugin : 26 paramètres du §14, moteur au rythme ×4 (`juce::dsp::Oversampling`), MIDI à l'échantillon près.
- `GmzRender --wav` : 6 scénarios d'écoute, questions dans `docs/LISTENING_CHECKLIST.md`.

### Fait
- Voix complète, normalisations en dur : le patch init sonne sans câble. MONO (défaut) et POLY 2–8 voix.
- 31 tests verts sur les presets debug, tests (`-Werror`), asan et release (universal) ; zéro warning dans notre code.
  Mesures couvertes : 1 V/oct ±3 cents de do1 à do7, octaves, FREQUENCY, FINE TUNE, sync dur (OSC 2 périodique sur
  OSC 1), auto-oscillation à ±10 cents de la coupure et suivi 1:1, perte de basses = 1/(1+k) ±1 dB, pente 24 dB/oct,
  temps ADSR ±8 %, glide LCR/LCT/EXP, Gated et Legato Glide, mixeur linéaire puis saturé, POLY (4 voix, crête < 0 dBFS,
  retour au silence), HIGH PASS −3 dB, ATTENUATOR +8 V.
- pluginval niveau 5 : SUCCESS ; `auval` : AU VALIDATION SUCCEEDED (sans warning).
- Rendus `renders/phase3/*.wav` (48 kHz / 24 bits, crêtes entre −6 et −10 dBFS, aucun DC).

### À faire
- ~~Checkpoint d'écoute~~ : validé tel quel (« pile ce que je veux »), aucune constante modifiée.
- Sauvegarder les réglages globaux de la voix dans le state (avec le menu, phase 8).
- Mesurer le CPU (cible < 5 % d'un cœur M1 en MONO, < 25 % en POLY 8 voix) ; pas encore optimisé (tan et exp2 par
  échantillon et par voix).
- Phase 4 : LFO, S/H, molettes, pitch bend, KB VEL.
