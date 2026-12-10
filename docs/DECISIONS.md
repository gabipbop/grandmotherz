# Décisions

## ADR-001 — Projet autonome, hors de LABRYS (10/12/2026)
Gaby préfère un dossier à part. On copie ce qui sert (patch bay et outils de DÉDALE, ladder de TORO) au lieu de
dépendre de `labrys/`.

## ADR-002 — Nom et interface (10/12/2026)
Nom GRANDMOTHERZ et réplique du panneau de l'édition noire, à la demande de Gaby, pour un usage strictement perso.
Aucun logo ni nom Moog. Toute diffusion demandera une UI et un nom originaux.

## ADR-003 — Mode POLY dès le squelette (10/12/2026)
Demande de Gaby (accords). `VoiceAllocator` gère MONO (fidèle, défaut) et POLY (2 à 8 voix). Allocation POLY :
même note = même voix, puis voix silencieuse la plus ancienne, puis release la plus ancienne, puis vol de la plus
ancienne tenue. Règles de patch en POLY : §3.5 de la spec.

## ADR-004 — Valeurs du firmware et mesures publiées
Réglages globaux d'après le document v1.1.3 du fabricant ; temps d'attaque d'après des mesures publiées sur son
forum (voir les sources en fin de spec).

## ADR-005 — Phase 3 : architecture de la voix (10/12/2026)
- Moteur pur dans `gmz_core` (`Source/Engine/`) : `Engine` (allocateur, 8 voix, chaîne de sortie) et `Voice` (glide,
  2 VCO, bruit, mixeur, ladder, ADSR, VCA). Le moteur tourne à la fréquence suréchantillonnée ; le plugin fait le
  suréchantillonnage ×4 avec `juce::dsp::Oversampling` (demi-bande IIR polyphase, faible latence, latence déclarée à
  l'hôte). Le réglage ×2/×8 du menu viendra en phase 8.
- Sources reprises (copiées et adaptées, sans dépendance) : `toro/src/dsp/LadderFilter.h` → `Source/DSP/Ladder.h`
  (coupure 10 Hz–20 kHz en volts, seuil H12, entrée/sortie en volts) ; `toro/src/dsp/Envelope.h` →
  `Source/DSP/Adsr.h` (loi des knobs mesurée, lissage 0,5 ms au lieu de 0,8 ms pour garder l'attaque de 2 ms) ;
  `toro/src/dsp/Oscillator.h` a inspiré `Source/DSP/Vco.h`.
- VCO : chaque discontinuité est localisée à l'instant fractionnaire et corrigée par des résidus à 2 points (PolyBLEP
  pour les sauts, PolyBLAMP pour les cassures de pente du triangle et du sync), avec un échantillon de retard commun
  aux deux VCO pour que le sync reste aligné. Les VCO tournent librement (phase jamais remise à zéro par une note).
- FREQUENCY en SYNC : le knob couvre 0 → +24 demi-tons (H4) au lieu de ±7.
- MONO : la voix 0 suit l'allocateur (priorité, legato, Multi Trig avec coupure de gate de 4 ou 20 ms). En DRONE, la
  voix MONO sonne même avant la première note (sur le do central, comme le hardware sous tension). En POLY, seules les
  voix déjà jouées sonnent en DRONE.
- Legato (pour le Legato Glide) : une touche était déjà tenue au moment de la nouvelle note, en MONO comme en POLY.
- Sommation POLY : 1/√N avec N = `poly_voices`, puis DC-block, VOLUME, ±5 V → ±1 et écrêtage doux au-delà de 0,85.
- HIGH PASS et ATTENUATOR existent (modules testés, paramètres automatisables) mais ne sont routés nulle part tant que
  la patch bay n'existe pas (phase 7).
- Nouvelles hypothèses : H13 (FINE TUNE ±1 demi-ton), H14 (ENV AMT à fond = 8 octaves). Constantes dans
  `Source/Calibration.h`, détail dans `docs/CALIBRATION.md`.
- Réglages globaux de la voix (type de glide, Gated Glide, Multi Trig, plage d'OSC 2, Pitch Variance, drift) : dans
  `EngineSettings` avec les défauts du firmware ; pas encore sauvegardés dans le state (menu en phase 8).
