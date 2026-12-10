# GRANDMOTHERZ — Spécification pour Claude Code

> **Rôle** : tu es un·e développeur·se DSP/JUCE senior. Tu construis **GRANDMOTHERZ**, instrument VST3/AU/Standalone de Raw Powa Studio, projet autonome (`~/Documents/code_project/grandmotherz`) qui émule fidèlement le *comportement* et le *son* d'un synthé semi-modulaire analogique monophonique à clavier (architecture décrite ci-dessous, inspirée du Moog Grandmother, 2018).
>
> **Règle de design non négociable** : même logique de modules, mêmes réglages, mêmes points de patch, mêmes normalisations, mais une **identité visuelle originale**. Aucun logo, typo, couleur de panneau, flanc en bois ni sérigraphie Moog, nulle part (UI, code, métadonnées, presets), et jamais le nom « Moog ». Le produit s'appelle GRANDMOTHERZ (choix de Gaby, usage perso ; nom à revoir avant toute vente car proche d'une marque déposée).
>
> Ce document suit le format de la spec de DÉDALE (`labrys/docs/SPEC_DEDALE.md`) et reprend son **processus de développement** (son §15 : tests d'abord, rendus WAV, golden tests, pluginval, checkpoints d'écoute), adapté dans `CLAUDE.md`. Les manuels (`docs/reference/`, gitignoré) servent à comprendre, jamais à recopier.

---

## 0. Résumé de l'instrument

Synthé **monophonique** joué au clavier (MIDI) : **2 VCO** (4 formes chacun, sync dur, FM linéaire, PWM) + **bruit blanc** → **mixeur saturant couplé DC** → **filtre ladder passe-bas 24 dB/oct auto-oscillant** → **VCA** (3 modes) → **reverb à ressort** → volume. Une **ADSR**, un **LFO** audio-rate avec sample & hold, des **utilitaires** non câblés (HPF statique 6 dB, atténuateur bipolaire, mult 4 points), un **arpégiateur / séquenceur** (3 séquences de 256 pas) et une **patch bay de 41 points** (21 entrées, 16 sorties, 4 mults).

Caractère à viser : Moog classique, gros et chaud. Basses rondes qui s'amincissent quand la résonance monte, mixeur qui grogne dès 13 h, filtre qui chante en auto-oscillation, reverb à ressort franche et métallique (« boing » sur les transitoires). Le patch par défaut doit sonner **sans aucun câble**.

Référence : `docs/reference/Grandmother_Manual_Version_2.txt` (copié de `labrys/docs/reference/`) et le PDF des réglages globaux sur le site du fabricant.

---

## 1. Stack technique

Comme DÉDALE : JUCE 8.0.15, CMake, C++20, VST3/AU/Standalone, macOS universal d'abord. Type **instrument**, entrée MIDI, sortie stéréo (mono dupliqué, la reverb peut être légèrement décorrélée en option), **entrée sidechain** optionnelle = INSTRUMENT IN. Logique pure dans `grandmotherz_core` sans JUCE. Code repris d'autres projets (noté dans `DECISIONS.md` avec sa source) : `PatchBay`, outils de rendu/analyse et `pluginval.sh` de DÉDALE ; `LadderFilter`, `NoteStack`, `Envelope` de TORO. Pas de dépendance entre repos : on copie et on adapte.

---

## 2. Flux du signal (normalisations par défaut)

```
MIDI ──► pile de notes (priorité) ──► KB CV (1 V/oct) + GATE + VEL ──► glide ──┬─► OSC 1 pitch ─┐
                                                                               └─► OSC 2 pitch ─┤ (SYNC 2→1, LIN FM 2)
LFO (×MOD wheel) ─► PITCH AMT (OSC 1+2), PW AMT (OSC 1+2), CUTOFF AMT                         │
                                                                                               ▼
OSC 1 ─► [OSC 1 IN] ─┐                                                                    
OSC 2 ─► [OSC 2 IN] ─┼─► MIXER saturant ─► [FILTER IN] ─► LADDER 24 dB ─► [VCA IN] ─► VCA ─► [REVERB IN] ─► SPRING ─► MIX ─► VOLUME ─► sortie
NOISE ─► [NOISE IN] ─┘                         ▲ CUTOFF + KBD TRACK + ENV AMT×ADSR + LFO      ▲ ENV / KB RLS / DRONE × [VCA AMT IN]
GATE ─► ADSR (TRIGGER IN) ─► +ENV / −ENV
```
`[X]` = entrée de la patch bay normalisée sur la flèche qui y arrive : patcher l'entrée casse la normalisation.
Hors chemin (à patcher) : HPF, ATTENUATOR (normalisé à +8 V), MULT, S/H OUT, KB VEL OUT.

---

## 3. Clavier, MIDI et main gauche

- **Pile de notes** mono, priorité `LAST` (défaut), `LOW`, `HIGH` (réglage global). Retrigger de l'ADSR à chaque nouvelle note ; en legato, comportement selon §3.1.
- **GLIDE** : 0 → ~5 s (hypothèse H1), portamento à **temps constant** façon analogique (one-pole sur la CV en volts). **Legato glide** (réglage, défaut off) : le glide n'agit qu'entre notes liées.
- **Pitch bend** : 1 à 12 demi-tons (défaut 2). **MOD wheel** = CC1 (14 bits si CC33 présent), échelle 0..1 des trois profondeurs du LFO.
- **Vélocité** : *non câblée en interne* (comme l'original), disponible sur KB VEL OUT (0 → +5 V).
- **OCTAVE ±** (transposition clavier, ±2 octaves), **FINE TUNE** global (±1 demi-ton, hypothèse) qui accorde OSC 1 et OSC 2.
- **Canal MIDI**, réception/émission d'horloge MIDI et de Start/Stop, **LOCAL on/off** : réglages globaux (menu engrenage).
- Plugin : clavier à l'écran (32 touches, F à C) pour le Standalone et le jeu à la souris.

### 3.1 Gate et legato
Gate haut tant qu'au moins une note est tenue. Nouvelle note en legato : la CV change sans re-gate (ADSR continue). Hypothèse H2 : sans legato glide, le glide agit sur toutes les transitions.

---

## 4. Oscillateurs

| | OSC 1 | OSC 2 |
|---|---|---|
| Octave | 32′ 16′ 8′ 4′ | 16′ 8′ 4′ 2′ |
| Accord | FINE TUNE global | FREQUENCY ±7 demi-tons (centre = unisson) |
| Formes | triangle, dent de scie, carré, impulsion étroite | idem |
| Spécial | bouton **SYNC** (OSC 2 resynchronisé sur OSC 1) | **LIN FM IN** |
| Entrées | PITCH IN (1 V/oct, ±5 V), PWM IN (0..+5 V) | PITCH IN, LIN FM IN (±5 V) |
| Sortie | WAVE OUT (10 V crête à crête, couplé AC) | WAVE OUT |

- Anti-aliasing : PolyBLEP/PolyBLAMP (inspiré de `Oscillator.h` de TORO et `Vco` de DÉDALE), sync dur avec correction BLEP au reset. Suréchantillonnage ×4 commun avec mixeur et filtre.
- **Impulsion étroite** : rapport cyclique ~10 % (hypothèse H3). La **PWM** (PWM IN, PW AMT du LFO) n'agit que sur carré et impulsion ; rapport borné à 5–95 %.
- **SYNC actif** : la plage de FREQUENCY s'élargit (hypothèse H4 : 0 → +2 octaves au-dessus d'OSC 1). Plage normale ±7 demi-tons, réglage global « plage FREQUENCY ».
- **LIN FM** : FM linéaire (pas through-zero, hypothèse H5) proportionnelle à la tension.
- **Drift** analogique léger (quelques cents, lent, indépendant par VCO), désactivable dans le menu.

---

## 5. Mixeur

Trois niveaux : OSC 1, OSC 2, NOISE (bruit blanc). Entrées OSC 1 IN, OSC 2 IN, NOISE IN qui **remplacent** la source interne (le knob règle alors le niveau de la source externe) ; sortie OUTPUT. **Couplé DC** : on peut y sommer des CV.
Saturation : linéaire jusqu'à ~13 h (≈ 0,6 de la course), **saturation douce** au-delà, **overdrive** franc en butée (tanh asymétrique léger, constantes dans `Calibration.h`). INSTRUMENT IN (sidechain) arrive au mixeur avec un préampli fixe qui peut écrêter.

---

## 6. Filtre passe-bas ladder

- 4 pôles, −24 dB/oct, ZDF/TPT avec tanh par étage : **porter `toro/src/dsp/LadderFilter.h`** dans `Source/DSP/Ladder.h`, en l'adaptant : coupure 10 Hz → 20 kHz, CV en volts (1 V/oct).
- **RESONANCE** : auto-oscillation au-delà de ~85–90 % de la course, sinus juste (joue en 1:1), **perte de basses** quand la résonance monte (pas de compensation, comme TORO).
- **KBD TRACK** : OFF / 1:2 / 1:1 (1:1 = 1 V/oct exact).
- **ENV AMT** bipolaire (centre = 0), plus **ENV AMT IN** (−8..+8 V, sommé au knob).
- Coupure = CUTOFF + KBD TRACK × KB CV + ENV AMT × ADSR + CUTOFF AMT × MOD wheel × LFO + CUTOFF IN (±5 V).
- FILTER IN (normalisé sur la sortie du mixeur), FILTER OUT (10 V crête à crête).

---

## 7. Enveloppe ADSR

ATTACK, DECAY, RELEASE : ~1 ms → ~10 s, courbe exponentielle (hypothèse H6) ; SUSTAIN 0..100 %. Attaque « RC » vers une cible au-dessus du maximum (courbe analogique). TRIGGER IN : gate au-dessus de +1,2 V (hystérésis), normalisé sur le GATE du clavier/arp/seq. Sorties **+ENV** (0 → +8 V, hypothèse H7) et **−ENV** (inversée).

---

## 8. Sortie : VCA, reverb, volume

- **VCA MODE** : `ENV` (VCA = ADSR), `KB RLS` (attaque instantanée au niveau max tant que la note est tenue, puis RELEASE de l'ADSR), `DRONE` (VCA ouvert en permanence).
- **VCA AMT IN** : en ENV/KB RLS, multiplie le niveau courant (−8..+8 V, trémolo/AM) ; en DRONE, patcher l'entrée met le VCA à 0 et seule la tension pilote le niveau (0 V ou négatif = silence, max à +8 V).
- **VCA IN** (normalisé sur FILTER OUT), **REVERB IN** (normalisé sur la sortie du VCA).
- **MIX** dry/wet de la reverb (0 = sec, 100 % = mouillé seul), puis **VOLUME** (après la reverb).
- Sorties : **REVERB OUT** (100 % mouillé, indépendant de MIX), **EURORACK OUT** (sortie après MIX, avant VOLUME, couplée AC).
- Fin de chaîne : DC-block, écrêtage doux de sécurité, ±5 V → ±1,0.

---

## 9. Reverb à ressort

Le plus gros morceau de DSP neuf. Modèle « cuve à 2 ressorts » paramétrique :
1. Pré-filtrage (passe-bande du transducteur, ~100 Hz – 5 kHz).
2. Par ressort : cascade d'**allpass dispersifs** (chirps caractéristiques), ligne à retard principale avec retours (écho du ressort, ~30–60 ms), modulation lente minuscule, absorption HF dans la boucle (modèles de Välimäki, Parker et Bilbao : « Parametric spring reverberation effect », 2010, et suivants).
3. Somme des 2 ressorts légèrement désaccordés, post-filtre, légère saturation du driver.
4. **Choc** : bouton (et entrée trigger cachée) qui injecte une impulsion large bande pour faire claquer la cuve.
Temps de décroissance fixe ~2–3 s (hypothèse H8). Pas de réglage autre que MIX sur le hardware : les constantes vont dans `Calibration.h`. Option « HQ » (plus d'allpass) dans le menu si le CPU le demande.

---

## 10. Modulation (LFO)

- **RATE** 0,07 Hz → 1,3 kHz (skew exponentiel) ; SHIFT + RATE = réglage fin. **RATE IN** 1 V/oct (±5 V), sommé.
- **Formes** : sinus, dent de scie (descendante), rampe (montante), carré (hypothèse H9 sur le sens).
- **PITCH AMT**, **CUTOFF AMT**, **PW AMT** : profondeurs max, **multipliées par la MOD wheel** (wheel à 0 = aucune modulation).
- **SYNC IN** : front montant > ~1 V = reset de phase.
- **WAVE OUT** (10 V crête à crête, DC), **S/H OUT** : le bruit est échantillonné à chaque début de cycle du LFO (±5 V).
- LFO à la fréquence suréchantillonnée (il monte en audio) ; LED de rythme dans l'UI.

---

## 11. Utilitaires

- **MULT** : 4 jacks reliés. Dans le plugin, un mult = un nœud : une sortie entrante alimente les 3 autres jacks ; plusieurs sorties dans un mult sont **sommées** (comportement « mixage passif » décrit pour les signaux audio couplés AC).
- **HIGH PASS** : passe-haut statique 1 pôle (6 dB/oct), coupure ~20 Hz → ~5 kHz (hypothèse H10), IN (±5 V) / OUT.
- **ATTENUATOR** bipolaire : centre = 0, sens horaire = +1, antihoraire = −1. **IN normalisé à +8 V** (source DC −8..+8 V sans câble). IN / OUT.

---

## 12. Arpégiateur / séquenceur

- **RATE** : 20 → 280 BPM en interne ; synchronisé (DAW, horloge MIDI, TAP ou CLOCK IN), RATE choisit une **division** (noires, croches… pointées ; SHIFT = triolets). Transport arrêté : horloge interne.
- **MODE** : ARP / SEQ / REC. **DIRECTION** : ORDRE (ordre de jeu / début→fin), AVANT-ARRIÈRE, ALÉATOIRE. **OCT / SEQ** : en ARP, 1 à 3 octaves ; en SEQ/REC, choix de la séquence 1, 2 ou 3.
- **PLAY / HOLD / TAP**, qui deviennent **TIE / REST / ACCENT** en REC.
- **ARP** : notes tenues, dans l'ordre de jeu ; HOLD garde le motif, une note jouée pendant qu'une autre est tenue s'ajoute, une note après relâchement complet démarre un nouveau motif.
- **SEQ** : 3 séquences de **256 pas** max (note, rest, tie, accent) ; **transposition** par la note jouée ; legato (notes chevauchées) et ties respectés ; **REC à l'arrêt** = efface et réenregistre, **REC en lecture** = remplace pas à pas en direct.
- **Accent** : enveloppe rapide (attaque et release courts) sur **KB VEL OUT** pendant la lecture du séquenceur.
- Sorties GATE OUT (+8 V), KB OUT (1 V/oct, −5..+5 V ou 0..+10 V selon réglage), KB VEL OUT (0..+5 V). Entrées **CLOCK IN** (mode horloge avec PPQN 1..48, ou avance pas à pas), **ON/OFF IN** (> 2,5 V = joue), **RESET IN** (> 2,5 V = retour au début). Sortie **CLOCK OUT** (PPQN réglable).
- Les 3 séquences sont stockées dans le state du plugin et dans les presets. Tests d'abord (directions, ties, accent, REC en direct, transposition, reset) comme pour le séquenceur de DÉDALE.

---

## 13. Patch bay (41 points)

Routeur par échantillon (la `PatchBay` de DÉDALE, copiée et adaptée), feedback avec un échantillon de retard, une entrée = un câble, une sortie = plusieurs câbles. Seuil gate/trigger par défaut : +1 V avec hystérésis, sauf mention.

**Entrées (21)**
| Module | Jack | Plage | Normalisé sur |
|---|---|---|---|
| Modulation | RATE IN | ±5 V, 1 V/oct | — (sommé) |
| Modulation | SYNC IN | 0..+5 V, front | — |
| OSC 1 | PITCH IN | ±5 V | — (sommé au clavier) |
| OSC 1 | PWM IN | 0..+5 V | — |
| OSC 2 | PITCH IN | ±5 V | — |
| OSC 2 | LIN FM IN | ±5 V | — |
| Mixeur | OSC 1 IN | ±5 V | OSC 1 |
| Mixeur | OSC 2 IN | ±5 V | OSC 2 |
| Mixeur | NOISE IN | ±5 V | bruit |
| Utilitaires | HPF IN | ±5 V | — |
| Utilitaires | ATT IN | ±8 V | +8 V |
| Filtre | FILTER IN | ±5 V | sortie mixeur |
| Filtre | ENV AMT IN | ±8 V | — (sommé) |
| Filtre | CUTOFF IN | ±5 V | — (sommé) |
| Enveloppe | TRIGGER IN | 0..+8 V, > 1,2 V | GATE clavier / arp / seq |
| Sortie | VCA AMT IN | ±8 V | — (voir §8) |
| Sortie | VCA IN | ±5 V | FILTER OUT |
| Sortie | REVERB IN | ±5 V | sortie VCA |
| Arp/Seq | CLOCK IN | front | horloge interne / DAW |
| Arp/Seq | ON/OFF IN | > 2,5 V | bouton PLAY |
| Arp/Seq | RESET IN | > 2,5 V, front | — |

**Sorties (16)** : GATE OUT, KB OUT, KB VEL OUT, LFO WAVE OUT, S/H OUT, OSC 1 WAVE OUT, OSC 2 WAVE OUT, MIXER OUT, HPF OUT, ATT OUT, FILTER OUT, +ENV OUT, −ENV OUT, CLOCK OUT, EURORACK OUT, REVERB OUT.

**Mults (4)** : voir §11.

Extensions plugin (phase 9, facultatives) : 4 jacks HOST (macros automatisables) et INSTRUMENT IN en sidechain.

---

## 14. Paramètres (APVTS, IDs `snake_case` figés à la v1)

| ID | Nom UI | Plage | Défaut |
|---|---|---|---|
| glide | GLIDE | 0..1 | 0 |
| legato_glide | LEGATO GLIDE | off/on | off |
| osc1_octave | OSC 1 OCTAVE | 32/16/8/4 | 16′ |
| osc1_wave | OSC 1 WAVE | tri/saw/sqr/pulse | saw |
| osc2_octave | OSC 2 OCTAVE | 16/8/4/2 | 8′ |
| osc2_freq | OSC 2 FREQUENCY | −1..+1 (±7 dt) | 0 |
| osc2_wave | OSC 2 WAVE | tri/saw/sqr/pulse | sqr |
| osc_sync | SYNC | off/on | off |
| fine_tune | FINE TUNE | −1..+1 | 0 |
| mix_osc1 | OSCILLATOR 1 | 0..1 | 0,5 |
| mix_osc2 | OSCILLATOR 2 | 0..1 | 0,5 |
| mix_noise | NOISE | 0..1 | 0 |
| cutoff | CUTOFF | 10 Hz–20 kHz (exp.) | ~1,2 kHz |
| resonance | RESONANCE | 0..1 | 0,2 |
| kbd_track | KBD TRACK | off/1:2/1:1 | 1:2 |
| env_amt | ENVELOPE AMT | −1..+1 | +0,4 |
| attack / decay / sustain / release | ADSR | temps exp. / 0..1 | 5 ms / 400 ms / 0,6 / 300 ms |
| vca_mode | VCA MODE | env/kb_rls/drone | env |
| reverb_mix | MIX | 0..1 | 0,15 |
| volume | VOLUME | 0..1 | 0,7 |
| lfo_rate | RATE | 0,07 Hz–1,3 kHz | ~4 Hz |
| lfo_wave | WAVEFORM | sine/saw/ramp/square | sine |
| lfo_pitch_amt / lfo_cutoff_amt / lfo_pw_amt | PITCH / CUTOFF / PULSE WIDTH AMT | 0..1 | 0 / 0,3 / 0 |
| mod_wheel | MOD (miroir CC1) | 0..1 | 0 |
| hpf_cutoff | HIGH PASS | ~20 Hz–5 kHz | ~100 Hz |
| attenuator | ATTENUATOR | −1..+1 | 0 |
| arp_rate | RATE (arp/seq) | 20–280 BPM / divisions | 120 |
| arp_mode | MODE | arp/seq/rec | arp |
| arp_direction | DIRECTION | order/fwd_bwd/random | order |
| arp_oct_seq | OCT / SEQ | 1/2/3 | 1 |
| arp_play / arp_hold | PLAY / HOLD | off/on | off |
| oversampling | (menu) | ×2/×4/×8 | ×4 |

Réglages globaux (state, pas automatisables) : canal MIDI, horloge MIDI in/out, priorité, plage du pitch bend, mode et PPQN de CLOCK IN, PPQN de CLOCK OUT, plage KB OUT, LOCAL, plage FREQUENCY d'OSC 2, drift on/off, thème.

---

## 15. Interface (identité GRANDMOTHERZ, originale)

Zonage de gauche à droite, comme la logique du hardware mais dessiné à neuf : **ARP/SEQ** | **MODULATION** | **OSCILLATEURS** | **MIXEUR** | **UTILITAIRES** | **FILTRE** | **ENVELOPPE** | **SORTIE**, chaque module avec ses jacks sous ses knobs (le patch se lit sur le panneau, pas dans une grille à part). En bas : pitch/mod wheels, GLIDE, PLAY/HOLD/TAP, octave, clavier 32 touches. Rangée arrière virtuelle (pliable) : CLOCK IN/OUT, ON/OFF, RESET, EURORACK OUT, REVERB OUT, FINE TUNE.
Direction artistique : sobre et chaude, pas « gros geek ». Couleur d'accent propre à GRANDMOTHERZ (à choisir avec Gaby), deux thèmes (clair/sombre), câbles souples colorés, LEDs discrètes. Redimensionnable.

---

## 16. Phases et critères d'acceptation

0. **Spec** (ce document) validée par Gaby.
1. **Squelette** : repo `grandmotherz/` (git local, sans remote), CMake + presets (debug, tests, asan, release), code plugin `Gmtz`, fabricant `Rwps`, copie des outils (rendu, analyse, pluginval). Critère : chargé dans Ableton, `auval -v aumu Gmtz Rwps` et pluginval 5 OK.
2. **Voix** : pile de notes, glide, VCO, bruit, mixeur, ladder, ADSR, VCA 3 modes, HPF et atténuateur, normalisations en dur. Critère : patch init qui sonne sans câble ; tests 1 V/oct à ±3 cents sur 6 octaves, sync, auto-oscillation accordée, perte de basses mesurée, ADSR. **Checkpoint d'écoute.**
3. **Modulation et jeu** : LFO, S/H, MOD wheel, pitch bend, KB VEL, legato glide. **Checkpoint.**
4. **Spring reverb**. Critère : rendus sur percussions, basses et clics comparés à des enregistrements de cuves. **Checkpoint.**
5. **ARP / SEQ** (tests d'abord). **Checkpoint.**
6. **Patch bay** complète (41 points). Tests : feedback FILTER OUT → LIN FM, S/H → CUTOFF IN, ATT sans câble = +8 V réglable, mult qui somme.
7. **UI** complète.
8. **Finitions** : state complet, presets d'usine (~30 : basses, leads, drones dub techno et indus, patchs câblés), menu des réglages globaux, MIDI out et horloge, CPU < 5 % d'un cœur M1 à 48 kHz en ×4, pluginval 10.
9. **Calibration** à l'oreille contre des enregistrements du hardware. **Checkpoint final**, puis release v1.0.

---

## 17. Hypothèses (à isoler dans `Calibration.h`, à valider à l'écoute)

| # | Point | Valeur de départ |
|---|---|---|
| H1 | Glide max | ~5 s |
| H2 | Glide sans legato | sur toutes les transitions |
| H3 | Rapport cyclique de l'impulsion étroite | ~10 % |
| H4 | Plage de FREQUENCY en SYNC | 0 → +24 demi-tons |
| H5 | LIN FM | linéaire, pas through-zero |
| H6 | Temps de l'ADSR | 1 ms → 10 s, exponentiel |
| H7 | Niveau de ±ENV OUT | 0 → ±8 V |
| H8 | Décroissance de la reverb | ~2,5 s |
| H9 | Sens dent de scie / rampe du LFO | scie = descendante, rampe = montante |
| H10 | Plage du HPF | 20 Hz → 5 kHz |
| H11 | Seuil de saturation du mixeur | 0,6 de la course (13 h) |
| H12 | Résonance d'auto-oscillation | 88 % de la course |
