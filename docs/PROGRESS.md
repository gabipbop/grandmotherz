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

## Phase 4 — Modulation : validée par Gaby le 10/12/2026 (checkpoint d'écoute), mergée dans `main`, tag `v0.4.0`

### Plan
- `gmz_core` : `DSP/Lfo.h` (RATE 0,07 Hz–1,3 kHz exponentiel + RATE IN 1 V/oct, sinus / scie descendante / rampe
  montante / carré, ±5 V, anti-repliement PolyBLEP pour monter en audio, reset de phase par front montant > 1 V
  sur SYNC IN, S/H : bruit échantillonné à chaque début de cycle).
- `Engine` : un seul LFO global (aussi en POLY), profondeurs PITCH / CUTOFF / PULSE WIDTH AMT × molette MOD,
  molette PITCH (plage 0–12 demi-tons, défaut 2) sur OSC 1 et OSC 2, même modulation pour toutes les voix.
  Vélocité mémorisée par voix pour KB VEL OUT (non câblée).
- Plugin : paramètres `lfo_rate`, `lfo_wave`, `lfo_pitch_amt`, `lfo_cutoff_amt`, `lfo_pw_amt`, `pitch_wheel`,
  `mod_wheel` ; MIDI pitch bend, CC1 + CC33 (14 bits).
- Tests d'abord : fréquence aux bornes, formes et sens, S/H une fois par cycle, MOD à 0 = aucune modulation, pitch
  bend ±2 demi-tons exacts, modulation identique sur toutes les voix en POLY.
- `GmzRender --wav renders/phase4 4` : vibrato, wobble dub, PWM lente, S/H sur la coupure, LFO en audio (FM).

### Fait
- LFO, S/H, molettes MOD et PITCH, vélocité par voix, 7 paramètres APVTS ; MIDI pitch bend, CC1 + CC33.
- 40 tests verts (9 nouveaux) sur les presets debug, tests (`-Werror`), asan et release ; zéro warning.
  Couvert : RATE aux bornes (0,07 Hz et 1,3 kHz à ±0,1 %), formes et sens, ±5 V, justesse en audio, S/H une fois
  par cycle, SYNC IN sur front montant, MOD à 0 = aucune modulation, profondeurs max (H15, H16), pitch bend ±200 cents
  à ±1 cent et plage 0–12, POLY identique sur toutes les voix (même une note jouée en retard), vélocité sans effet sur
  le son, molettes MIDI puis automation dans le processor.
- pluginval niveau 5 : SUCCESS ; `auval` : AU VALIDATION SUCCEEDED.
- Rendus `renders/phase4/*.wav` (5 fichiers, crêtes entre −6 et −10 dBFS, aucun DC), questions dans
  `docs/LISTENING_CHECKLIST.md`.

### À faire
- ~~Checkpoint d'écoute~~ : validé tel quel (H15–H17 comprises).
- SHIFT + RATE (réglage fin) et LED de rythme : dans l'UI (phase 7). RATE IN, SYNC IN, WAVE OUT, S/H OUT, KB VEL OUT :
  câblables avec la patch bay (phase 7). Plage du pitch bend et plage de KB VEL OUT : menu des réglages (phase 8).

## Phase 5 — Spring reverb : validée par Gaby le 10/12/2026 (checkpoint d'écoute), mergée dans `main`, tag `v0.5.0`

### Plan
- `gmz_core` : `DSP/SpringReverb` (cuve à 2 ressorts d'après Välimäki, Parker et Abel 2010 : pré-filtre
  100 Hz–5 kHz, driver légèrement saturé, par ressort une boucle de chirps graves à 100 allpass étirés + une boucle
  de chirps aigus, retards 46 et 53 ms, absorption HF dans la boucle, modulation infime ; post-filtre, choc) et
  `Engine/OutputStage` (REVERB IN = sortie du VCA, MIX dry/wet, EURORACK OUT, VOLUME, DC-block, écrêtage doux).
- La reverb et la chaîne de sortie tournent à la fréquence de base, après la décimation du ×4 : le moteur rend la
  somme des voix (sortie du VCA, en volts).
- Paramètres `reverb_mix` (défaut 0,15) et `reverb_shock` (bouton du choc).
- Tests d'abord : stabilité 60 s de bruit, T60 2,5 s ±20 %, MIX 0 = sec exact, MIX 1 = sans sec, retard de groupe
  dispersif, aucune allocation dans le traitement.
- Mesure CPU (MONO et POLY 8 voix, ×4) avec `GmzRender --bench`. Rendus `renders/phase5/`.

### Fait
- Cuve à 2 ressorts (`DSP/SpringReverb`), chaîne de sortie à la fréquence de base (`Engine/OutputStage`),
  paramètres `reverb_mix` et `reverb_shock`. Le moteur rend la sortie du VCA en volts.
- 47 tests verts (7 nouveaux) sur debug, tests (`-Werror`), asan et release ; zéro warning dans notre code.
  Mesuré : T60 = 2,49 s (cible 2,5 s ±20 %), stable sur 60 s de bruit à ±5 V (crête du mouillé < 20 V, silence
  ensuite), dispersion (3 kHz arrive 12,8 ms après 400 Hz au premier passage), MIX 0 = sec exact même cuve
  cognée, MIX 1 = aucun son direct, REVERB OUT indépendant de MIX, choc audible, aucune allocation pendant le
  traitement.
- **CPU** (`build/release/GmzRender --bench`, processor complet, ×4, reverb comprise, MIX 0,3, Apple M5, 48 kHz,
  blocs de 256) : MONO 2,9 % d'un cœur, POLY 8 voix 10,4 % (cibles : < 5 % et < 25 %).
- Rendus `renders/phase5/*.wav` (5 fichiers), questions dans `docs/LISTENING_CHECKLIST.md`.

### À faire
- ~~Checkpoint d'écoute~~ : validé tel quel (H8, H18, H19, niveau du mouillé).
- Patch bay (phase 7) : REVERB IN, REVERB OUT, EURORACK OUT, entrée trigger du choc.

## Note pour la phase 8 (UI) — souhaits de Gaby, 10/12/2026
- Rendu **3D réaliste façon Synth Palace** : scène Blender scriptée, filmstrips de knobs, couches @1x / @2x.
- **Grosse texture acier / métal** pour le panneau.
- **Même disposition que les modules du vrai synthé** : chaque knob, sélecteur et jack à sa place exacte d'après
  `docs/reference/panel_black.png`.
- Priorité actuelle : le son d'abord ; l'UI vient en phase 8 (après la patch bay).

## Phase 6 — ARP / SEQ : validée par Gaby le 10/12/2026 (checkpoint d'écoute), mergée dans `main`, tag `v0.6.0`

### Plan
- `gmz_core` : `Sequencer/ArpSeq` (logique pure, sans allocation). Toutes les touches passent par lui : à l'arrêt
  elles vont au moteur telles quelles (et s'enregistrent en REC), en lecture ARP / SEQ produit les notes.
  Horloges : transport de la DAW (divisions paires, pointées, triolets), CLOCK IN (horloge ou pas à pas), TAP tempo,
  horloge interne 20–280 pas/min ; swing. Directions, octaves, HOLD, 3 séquences de 256 pas (note, rest, tie,
  accent, legato), REC à l'arrêt et en direct, transposition, enveloppe d'accent, GATE / KB / CLOCK OUT, ON/OFF IN,
  RESET IN.
- Plugin : paramètres `arp_rate`, `arp_triplet`, `arp_mode`, `arp_direction`, `arp_oct_seq`, `arp_play`, `arp_hold`
  et les boutons `arp_tap`, `arp_tie`, `arp_rest`, `arp_accent` ; transport de l'hôte ; séquences dans le state.
- Tests d'abord (`Tests/ArpSeqTests.cpp`), puis rendus `renders/phase6/`.

### Fait
- `Sequencer/ArpSeq` : horloges (hôte, CLOCK IN horloge / pas à pas, TAP, interne), swing, directions, octaves,
  HOLD, 3 séquences de 256 pas, REC à l'arrêt / en direct, transposition, accent, GATE / KB / CLOCK OUT, ON/OFF IN,
  RESET IN. 16 tests (`ArpSeqTests.cpp`) + 2 tests processor (state des séquences, ARP en POLY). 63 tests verts sur
  debug / tests / asan / release.
- Processor : transport de l'hôte, rendu du moteur à l'échantillon près de chaque note, boutons sur front montant,
  séquences dans le state (SpinLock en try-lock), KB VEL OUT = accent en lecture (câble d'aperçu vers CUTOFF IN).
- `GmzRender --wav renders/phase6 6` : 5 rendus (17–21), transport simulé et enregistrement de séquence au clavier.
- CPU (`GmzRender --bench`, Apple M5) : MONO 2,74 %, POLY 8 voix 10,81 % d'un cœur. pluginval 5 SUCCESS, auval OK.

### À faire
- ~~Checkpoint d'écoute~~ : validé tel quel (H20, H21, swing, transposition).

## Phase 7 — Patch bay : validée par Gaby le 10/12/2026 (checkpoint d'écoute), mergée dans `main`, tag `v0.7.0`

### Plan
- `gmz_core` : `Patch/PatchBay` (topologie : 21 entrées, 16 sorties, 4 mults), adaptée de la PatchBay de DÉDALE.
  Évaluation par échantillon dans le moteur (×4) : points globaux (LFO, ATT, HPF) puis chaque voix (entrées lues,
  sorties écrites au fil de la voix), puis réduction des sorties de voix pour les points globaux. Feedback à un
  échantillon. Règles POLY du §3.5.
- Processor : tranches de 16 échantillons (MIDI, ARP / SEQ, REVERB / EURORACK OUT vues par le moteur), REVERB IN
  rendu à part et décimé, CLOCK / ON/OFF / RESET IN vers l'ARP / SEQ, câbles dans le state, API connect /
  disconnect pour l'UI (copie de la topologie par FIFO).
- Tests d'abord (`Tests/PatchBayTests.cpp`), puis rendus `renders/phase7/`.

### Fait
- `PatchBay` + `JackReader` ; voix et moteur câblés : PITCH IN ×2, PWM IN (OSC 1), LIN FM, entrées du mixeur,
  FILTER IN, ENV AMT IN, CUTOFF IN, TRIGGER IN, VCA AMT IN, VCA IN, REVERB IN, RATE IN, SYNC IN, HPF, ATT,
  CLOCK / ON/OFF / RESET IN ; sorties GATE, KB, KB VEL, WAVE, S/H, OSC 1/2, MIXER, HPF, ATT, FILTER, ±ENV, CLOCK,
  EURORACK, REVERB. Le câble d'aperçu `Cables` des phases 4 à 6 est remplacé par la vraie patch bay.
- Sans câble, le son est identique au bit près à la v0.6.0 (rendus de la phase 6 comparés).
- 13 tests patch bay + 1 test processor (FIFO, state, ancien state sans câbles). 76 tests verts sur debug /
  tests / asan / release.
- CPU (`GmzRender --bench`, Apple M5) : MONO 3,08 %, POLY 8 voix 10,53 % d'un cœur (tranches de 16 échantillons
  et décimation sur 2 canaux : +0,3 point en MONO). pluginval 5 SUCCESS, auval OK.

### À faire
- ~~Checkpoint d'écoute~~ : validé tel quel (H22, H23, H24).
- Phase 8 : UI (câbles dessinés, branchement à la souris via `connect` / `disconnect`).

## Phase 9 — Finitions moteur (hors UI) : en cours (branche `phase-9-finitions-moteur`)

L'interface 3D (phase 8) est menée à part avec Gaby ; cette branche ne touche pas à l'UI.

### Plan
- Réglages globaux du firmware 1.1.3 (§14) dans le state : `Settings.h` (struct `GlobalSettings`), `State.cpp`
  (encodage nommé, valeurs bornées, défauts si absent). Suréchantillonnage ×2 / ×4 / ×8 changé à chaud.
- MIDI : canal d'entrée (ou tous), horloge MIDI reçue (24 PPQN, Start / Continue / Stop, SPP) selon MIDI CLOCK
  INPUT ; MIDI OUT des notes jouées (clavier et ARP / SEQ), des molettes, de l'horloge et de Start / Stop selon
  MIDI CLOCK OUTPUT ; LOCAL OFF.
- Presets : `PresetManager` (usine + utilisateur, fichiers `.gmzpreset` dans
  `~/Library/Application Support/Raw Powa Studio/GRANDMOTHERZ/Presets`, câbles et séquences inclus, réglages
  globaux exclus), ~30 presets d'usine en données, programmes de l'hôte.
- Tests d'abord (`Tests/PresetTests.cpp`), `GmzRender --presets` (mesure de chaque preset, démo des 8 meilleurs).

### Fait
- 30 réglages globaux persistés (priorité, multi trig et vitesse, plage d'OSC 2, pitch bend, plages KB OUT /
  KB VEL OUT, LOCAL, type de glide, gated glide, pitch variance, drift, swing, options du séquenceur, CLOCK IN mode
  et PPQN, CLOCK OUT PPQN et mode, horloge MIDI in, SPP, canaux MIDI in / out, horloge MIDI out, envoi des notes et
  des molettes, suréchantillonnage). Le Legato Glide reste le paramètre `legato_glide`.
- ARP / SEQ : horloge MIDI reçue (priorité hôte > CLOCK IN > horloge MIDI > TAP > interne), Start / Continue /
  Stop, Song Position Pointer.
- LOCAL OFF : le clavier et l'arp ne sortent plus que par KB OUT, GATE OUT, KB VEL OUT et MIDI OUT.
- 32 presets d'usine (Init + 31) : 7 basses, 2 séquences, 6 leads, 6 drones, 5 accords POLY, 5 patchs câblés.
  Mesurés par `GmzRender --presets renders/presets` : crêtes de −15 à −6,6 dBFS, aucun clip, aucun silence
  (`renders/presets/mesures.txt`). Démo des 8 meilleurs : `renders/presets/demo_8_presets.wav`.
- 14 presets « Patch Sheets » (demande de Gaby) recréés d'après les feuilles de patch du manuel Moog (section
  Presets, pages PDF 45 à 52 ; Organ Lead et Short Flutey Arp écartés) : positions lues en heures sur les schémas,
  câbles réels, source et interprétations dans la description de chaque preset. Mesurés : crêtes de −16,3 à
  −3,5 dBFS, aucun clip, aucun silence. Démo de 6 : `renders/presets/patchsheets/demo_6_patch_sheets.wav`.
  Le patchbook de l'édition noire et l'extrait « Patch & Tweak » ne sont plus en ligne chez Moog (404).
- Tests : 1 test ARP (horloge MIDI), 1 test moteur (LOCAL), 9 tests processor (réglages, suréchantillonnage,
  canaux et MIDI OUT, horloge MIDI in / out, presets d'usine et utilisateur, programmes).
- Bench (release, ×4) : MONO 2,90 % d'un cœur, POLY 8 voix 10,37 %. auval OK.
- pluginval niveau 10 : AU entièrement validé. En VST3, seul le test de restauration du state échoue, sur des
  interrupteurs choisis au hasard : pluginval leur écrit une valeur sous 0,5 (lue « off »), puis relit le cache de
  l'hôte VST3 de JUCE au lieu de la valeur du plugin. Preuve dans DECISIONS.md (ADR-010) : un hôte JUCE 8 qui
  rejoue le test retrouve tous nos paramètres après restauration, et le Bypass de JUCE échoue de la même façon.

### À faire
- Écoute de la démo des presets par Gaby.
- Menu des réglages globaux dans l'UI (phase 8) : l'API `getGlobalSettings` / `setGlobalSettings` est prête.
- Calibration contre le hardware (phase 10).

## Phase 8 — Interface (branche `phase-8-interface`, 10/12/2026)
### Plan
- Visuels rendus dans Blender (`design/3d-test/README.md`) compilés en BinaryData : fond, filmstrips, layout.json.
- Commandes à filmstrip reliées aux paramètres APVTS, câbles dessinés en direct, barre de presets, engrenage.

### Fait
- `Source/UI/Assets` : chargement du fond et des filmstrips (@1x, @2x dès que l'écran le demande) et de layout.json
  (68 commandes). Sans export au moment du build, le panneau reste vectoriel.
- `Source/UI/Controls` : potards (glisser vertical, double-clic = défaut, molette, fin avec SHIFT ou Maj),
  sélecteurs à crans, inverseurs 3 positions (KBD TRACK remappé 1:2 / OFF / 1:1), bouton SYNC, LEDs (ARP rate et
  LFO, lues sur le moteur), fader SUSTAIN, molettes PITCH (retour au centre) et MOD qui suivent aussi le MIDI reçu.
- `Source/UI/Cables` : câbles qui pendent (courbe, ombre portée, reflet, fiches colorées), glisser d'un jack à
  l'autre dans les deux sens, décrocher une entrée, lâcher dans le vide = retirer, clic droit / double-clic = retirer
  les câbles d'un jack. Les 4 jacks du MULT = mult 1 du moteur. Les câbles d'un preset apparaissent à son chargement.
- `Source/UI/TopBar` : presets (usine par catégorie, utilisateur), < >, SAVE, DEL (corbeille), SHIFT, POLY et
  nombre de voix, SHOCK, SETTINGS (les 30 réglages globaux + Legato Glide et triolets).
- Main gauche (GLIDE, PLAY / HOLD / TAP avec TIE / REST / ACCENT en REC ou avec SHIFT, molettes) et rangée arrière
  (FINE TUNE, CLOCK IN, ON/OFF IN, RESET IN, CLOCK OUT, EURORACK OUT, REVERB OUT) : dessin vectoriel sur acier
  repris du fond.
- Éditeur 1200 × 610, redimensionnable de 50 à 200 % en gardant les proportions.
- Alignement contrôlé contre `design/ui-assets/check_composite@2x.png` : écart moyen 0,5 %, les seules zones
  différentes sont des valeurs (SUSTAIN, SYNC, OCTAVE), pas des positions.
- Tests : 3 tests d'interface (taille, câble tiré à la souris, chaque preset affiché). 79/79 en debug, strict et
  release. pluginval 5 VST3 et AU OK, auval OK. Captures : `renders/ui/phase8.png` (Standalone),
  `renders/ui/patch@2x.png` (preset câblé Evolution Arp), `renders/ui/panneau@2x.png`.

### Écarts avec le panneau d'origine
- Main gauche et rangée arrière pas encore rendues dans Blender (vectoriel sur acier).
- INSTRUMENT IN dessiné mais sans entrée dans le moteur.
- Pas de clavier (voulu). SHIFT est une aide du plugin, pas un bouton du hardware.

