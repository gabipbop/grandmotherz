# Changelog

## [Non publié] — phase 8
### Phase 8 — Interface
- Panneau rendu dans Blender (fond et filmstrips @1x / @2x) avec les 68 commandes reliées aux paramètres.
- Câbles de patch dessinés en direct (courbe, ombre, reflet) et tirés à la souris.
- Barre de presets, menu des réglages globaux, SHIFT (réglage fin, TIE / REST / ACCENT), POLY, SHOCK.
- LEDs et molettes animées (le MIDI reçu fait bouger les molettes). Taille 50 à 200 %.

## [0.9.0] — 10/12/2026
### Phase 9 — Finitions du moteur (hors UI)
- Réglages globaux du firmware 1.1.3 sauvés dans le state (30 réglages), suréchantillonnage ×2 / ×4 / ×8 à chaud.
- MIDI : canal d'entrée, horloge MIDI reçue (Start / Continue / Stop, SPP), MIDI OUT (notes, molettes, horloge,
  Start / Stop), LOCAL OFF.
- Presets : gestionnaire (usine + utilisateur, câbles et séquences inclus), 32 presets d'usine, programmes de
  l'hôte. `GmzRender --presets <dossier>` : mesure de chaque preset et démo des 8 meilleurs.
- 14 presets « Patch Sheets » d'après les feuilles de patch du manuel, saisis en positions de knob ; démo de 6.

## [0.7.0] — 10/12/2026
### Phase 7 — Patch bay (validée à l'écoute par Gaby)
- Patch bay complète : 21 entrées, 16 sorties, 4 mults (sorties sommées), normalisations cassées par les câbles,
  feedback à un échantillon, évaluation par échantillon au ×4 (FM, sync et S/H à la vitesse audio).
- HIGH PASS et ATTENUATOR (normalisé à +8 V) enfin utilisables. TRIGGER IN, VCA AMT IN, ENV AMT IN, RATE IN,
  SYNC IN, CLOCK / ON/OFF / RESET IN de l'ARP / SEQ.
- POLY : câbles voix → voix dupliqués, global → voix identique, voix → global sommé (audio) ou dernière voix (CV).
- Câbles sauvés dans le state ; API `connect` / `disconnect` pour l'UI (FIFO vers le thread audio).
- Sans câble, son identique au bit près à la v0.6.0. `GmzRender --wav <dossier> 7` : 5 rendus d'écoute.

## [0.6.0] — 10/12/2026
### Phase 6 — Arpégiateur / séquenceur (validée à l'écoute par Gaby)
- ARP (ordre, aller-retour avec ou sans répétition des bouts, aléatoire ; 1–3 octaves ; HOLD) et SEQ / REC :
  3 séquences de 256 pas (note, rest, tie, accent, legato), REC à l'arrêt (efface) ou en direct (remplace),
  transposition par la note jouée.
- Horloges : transport de la DAW (divisions paires, pointées, triolets), CLOCK IN (horloge ou pas à pas), TAP tempo,
  horloge interne 20–280 ; swing. GATE / KB / CLOCK OUT, ON/OFF IN et RESET IN prêts pour la patch bay.
- Enveloppe d'accent sur KB VEL OUT. En POLY, l'arp tourne sur les voix.
- Paramètres `arp_rate`, `arp_triplet`, `arp_mode`, `arp_direction`, `arp_oct_seq`, `arp_play`, `arp_hold`,
  `arp_tap`, `arp_tie`, `arp_rest`, `arp_accent` ; séquences sauvées dans le state.
- `GmzRender --wav <dossier> 6` : 5 rendus d'écoute.

## [0.5.0] — 10/12/2026
### Phase 5 — Reverb à ressort (validée à l'écoute par Gaby)
- Cuve à 2 ressorts (modèle paramétrique de Välimäki, Parker et Abel) : transducteur 100 Hz–5 kHz, driver saturé,
  chirps graves (100 allpass étirés) et aigus, échos à 46 et 53 ms, absorption, modulation infime, T60 2,5 s.
- Chaîne de sortie à la fréquence de base : REVERB IN (sortie du VCA) → reverb → MIX → EURORACK OUT → VOLUME.
- Paramètres `reverb_mix` (0,15) et `reverb_shock` (choc de la cuve).
- `GmzRender --wav <dossier> 5` (5 rendus) et `GmzRender --bench` (charge CPU).

## [0.4.0] — 10/12/2026
### Phase 4 — Modulation (validée à l'écoute par Gaby)
- LFO 0,07 Hz–1,3 kHz (sinus, scie descendante, rampe montante, carré), anti-repliement PolyBLEP, reset par SYNC IN,
  RATE IN en 1 V/oct ; S/H échantillonné à chaque début de cycle. Un seul LFO, aussi en POLY.
- PITCH / CUTOFF / PULSE WIDTH AMT multipliés par la molette MOD (CC1, 14 bits avec CC33).
- Molette PITCH (pitch bend MIDI, plage 0–12 demi-tons, défaut 2) sur OSC 1 et OSC 2.
- Vélocité mémorisée par voix pour KB VEL OUT (non câblée, comme l'original).
- 7 paramètres : `lfo_rate`, `lfo_wave`, `lfo_pitch_amt`, `lfo_cutoff_amt`, `lfo_pw_amt`, `pitch_wheel`, `mod_wheel`.
- `GmzRender --wav <dossier> 4` : 5 rendus d'écoute de la modulation.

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
