# Changelog

## [0.3.0] — 10/12/2026
### Phase 3 — Voix (validée à l'écoute par Gaby)
- Voix complète : glide (LCR/LCT/EXP, Gated, Legato), 2 VCO PolyBLEP/BLAMP (4 formes, octaves, FREQUENCY, sync dur,
  LIN FM, PWM, drift, Pitch Variance), bruit blanc, mixeur saturant couplé DC, ladder 24 dB porté de TORO, ADSR
  2 ms–13 s à loi mesurée, VCA ENV / KB RLS / DRONE, volume. Patch init qui sonne sans câble.
- MONO (défaut, fidèle) et POLY 2–8 voix (sommation 1/√N). Suréchantillonnage ×4.
- 26 paramètres automatisables (§14). HIGH PASS et ATTENUATOR présents, routés en phase 7.
- `GmzRender --wav` : 6 scénarios d'écoute en WAV 48 kHz / 24 bits. 31 tests.

## [0.2.0] — 10/12/2026
- Panneau d'un noir plus profond (#0a0a0a).
- Spec validée, squelette du plugin (MIDI, allocateur de voix MONO/POLY, panneau en cadres).
