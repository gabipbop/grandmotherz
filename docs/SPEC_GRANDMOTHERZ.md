# GRANDMOTHERZ — Spécification pour Claude Code

> **Rôle** : tu es un·e développeur·se DSP/JUCE senior. Tu construis **GRANDMOTHERZ**, instrument VST3/AU/Standalone de Raw Powa Studio, projet autonome (`~/Documents/code_project/grandmotherz`) qui émule fidèlement le *comportement* et le *son* d'un synthé semi-modulaire analogique monophonique à clavier (architecture décrite ci-dessous, inspirée du Moog Grandmother, 2018).
>
> **Règle de design (choix de Gaby, 10/12/2026, usage strictement perso)** : l'interface reproduit **le panneau de l'édition noire** du hardware : même disposition des modules, mêmes libellés, même noir mat, mêmes accents rouges, typo la plus proche possible. Deux seules différences : le nom affiché est **GRANDMOTHERZ** et il n'y a **aucun logo ni nom Moog** (l'emplacement du logo reste vide). Cette ressemblance interdit toute diffusion : avant de vendre ou partager le plugin, il faudra une UI et un nom originaux.
>
> Ce document suit le format de la spec de DÉDALE (`labrys/docs/SPEC_DEDALE.md`) et reprend son **processus de développement** (son §15 : tests d'abord, rendus WAV, golden tests, pluginval, checkpoints d'écoute), adapté dans `CLAUDE.md`. Les manuels (`docs/reference/`, gitignoré) servent à comprendre, jamais à recopier.

---

## 0. Résumé de l'instrument

Synthé **monophonique** joué au clavier (MIDI) : **2 VCO** (4 formes chacun, sync dur, FM linéaire, PWM) + **bruit blanc** → **mixeur saturant couplé DC** → **filtre ladder passe-bas 24 dB/oct auto-oscillant** → **VCA** (3 modes) → **reverb à ressort** → volume. Une **ADSR**, un **LFO** audio-rate avec sample & hold, des **utilitaires** non câblés (HPF statique 6 dB, atténuateur bipolaire, mult 4 points), un **arpégiateur / séquenceur** (3 séquences de 256 pas) et une **patch bay de 41 points** (21 entrées, 16 sorties, 4 mults).

Caractère à viser : Moog classique, gros et chaud. Basses rondes qui s'amincissent quand la résonance monte, mixeur qui grogne dès 13 h, filtre qui chante en auto-oscillation, reverb à ressort franche et métallique (« boing » sur les transitoires). Le patch par défaut doit sonner **sans aucun câble**.

**Objectif n° 1 : la réplique la plus proche possible** (demande de Gaby, 10/12/2026). Concrètement :
- Chaque réglage, chaque position de sélecteur, chaque point de patch (les 41 + les 4 mults) et chaque réglage global du firmware 1.1.3 existe, avec la même plage et le même comportement.
- Les deux **molettes** (PITCH à retour au centre, MOD qui reste en place) sont dans l'UI et répondent au MIDI.
- Le son est validé par **mesures** (justesse, spectres des formes d'onde, réponse du filtre, temps d'enveloppe) puis **à l'oreille** contre des enregistrements du hardware, pas seulement « à l'inspiration ».
- Quand le manuel ne dit rien, on prend la mesure publiée la plus fiable et on la note dans `DECISIONS.md` avec sa source.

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

## 3. Clavier, notes, molettes et MIDI

### 3.1 Notes
- **Pile de notes** mono, priorité `LAST` (défaut), `LOW`, `HIGH`. Pas de clavier à l'écran ; transposition clavier de **−2 à +2 octaves** (SHIFT + ◄KB / KB►). Toute la plage MIDI est jouable depuis la DAW.
- **Gate et triggers** : gate haut tant qu'une note est tenue. **Multi Trig** (global, défaut off, aussi CC 95) : off = l'ADSR ne redémarre pas en legato ; on = chaque nouvelle note coupe le gate pendant 4 ms (rapide, défaut) ou 20 ms (lent) puis le relance.
- **Accord** : 1 V/oct exact, 12-TET ; **FINE TUNE** global (rear panel) qui accorde OSC 1 et OSC 2. **Pitch Variance** (global, off à ±40 cents) : légère dispersion aléatoire de la hauteur par note, comme le firmware.
- **Transposition** du séquenceur : à la note suivante (défaut) ou immédiate ; référence « première note » (défaut) ou do central.

### 3.2 Glide
- **GLIDE** : 0 = pas de glide, temps max mesuré à l'écoute (hypothèse H1 : ~5 s).
- **Type** (global) : `LCR` linéaire à vitesse constante (défaut : le temps dépend de l'intervalle), `LCT` linéaire à temps constant, `EXP` exponentiel (le portamento « analogique » classique).
- **Gated Glide** (défaut on) : le glide n'avance que tant que la touche est tenue. **Legato Glide** (défaut off, HOLD + GLIDE) : glide seulement entre notes liées.

### 3.3 Les deux molettes
- **PITCH** : molette à **retour au centre** (ressort animé dans l'UI), plage **0 à 12 demi-tons** (défaut 2), suit le pitch bend MIDI. Agit sur OSC 1 et OSC 2 (et donc sur KB OUT, comme le clavier).
- **MOD** : molette qui **reste où on la laisse**, 0..1, suit **CC1** (14 bits avec CC33). Elle multiplie les trois profondeurs du LFO (PITCH AMT, CUTOFF AMT, PULSE WIDTH AMT) : à 0, aucune modulation du LFO n'est entendue.
- Les deux molettes sont automatisables et envoient leur valeur en MIDI OUT si activé.

### 3.4 Vélocité et MIDI
- **Vélocité** : *non câblée en interne* (comme l'original), disponible sur KB VEL OUT (plage −5..+5 V par défaut, ou 0..+10 V).
- **Réglages MIDI** (menu engrenage) : canal d'entrée, canal de sortie séparé, horloge MIDI in (suivre horloge + Start/Stop, horloge seule, ignorer) et out, Song Position Pointer, filtres MIDI OUT (knobs, molettes, touches), **LOCAL on/off**.

### 3.5 Mode POLY (extension, s'écarte de l'original)
Demandé par Gaby pour jouer des accords. **MONO reste le défaut** et doit rester bit pour bit le comportement du hardware.
- Réglage `voice_mode` : MONO / POLY, et `poly_voices` 2..8 (défaut 6). En POLY, chaque voix possède : OSC 1, OSC 2 (sync, LIN FM, PWM), bruit, mixeur, ladder, ADSR, VCA, glide. Restent **uniques et communs** : LFO et S/H, atténuateur, HPF, mult, ARP/SEQ, reverb, volume.
- **Allocation** : voix libre la plus ancienne, sinon vol de la voix relâchée la plus ancienne, sinon de la plus ancienne tenue ; même note rejouée = même voix. Les priorités LOW/HIGH/LAST ne servent qu'en MONO.
- **Patch en POLY** : chaque point de patch est soit *par voix* (OSC, mixeur, filtre, enveloppe, entrées VCA, KB OUT, GATE, KB VEL), soit *global*.
  - câble voix → voix : dupliqué dans chaque voix (FILTER OUT → LIN FM marche note par note) ;
  - câble global → voix : la même tension pour toutes les voix (LFO → CUTOFF IN) ;
  - câble voix → global : somme des voix pour l'audio (vers HPF, REVERB IN, MULT), dernière voix déclenchée pour une CV (+ENV → RATE IN).
- **Drift et pitch variance** indépendants par voix (c'est ce qui rend les accords vivants). Gain de sommation 1/√N, puis la même chaîne de sortie.
- ARP en POLY : l'arpégiateur reste monophonique (il joue une voix à la fois, en tournant sur les voix pour laisser sonner les releases). SEQ idem.
- CPU : cible < 5 % d'un cœur M1 en MONO, < 25 % en POLY 8 voix (×4).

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
- **Formes d'onde** : on vise la forme *mesurée* du hardware, pas la forme idéale. Rampe de la dent de scie et coins du carré légèrement arrondis (bande passante finie), triangle un peu bombé, petit couplage AC sur les WAVE OUT (léger « tilt » du carré dans les graves). Comparaison spectrale (harmoniques 1 à 20) à des single-cycles enregistrés sur le hardware à la phase 10.
- **Impulsion étroite** : rapport cyclique ~10 % (hypothèse H3, à mesurer). La **PWM** (PWM IN, PW AMT du LFO) n'agit que sur carré et impulsion ; rapport borné à 5–95 %.
- **Plage de FREQUENCY** (global) : 0 à 18 demi-tons de part et d'autre, défaut ±7. **SYNC actif** : la plage s'élargit (hypothèse H4 : 0 → +24 demi-tons au-dessus d'OSC 1).
- **LIN FM** : FM linéaire (pas through-zero, hypothèse H5) proportionnelle à la tension.
- **Drift** analogique léger (quelques cents, lent, indépendant par VCO), en plus de la Pitch Variance du firmware ; désactivable dans le menu.

---

## 5. Mixeur

Trois niveaux : OSC 1, OSC 2, NOISE (bruit blanc). Entrées OSC 1 IN, OSC 2 IN, NOISE IN qui **remplacent** la source interne (le knob règle alors le niveau de la source externe) ; sortie OUTPUT. **Couplé DC** : on peut y sommer des CV.
Saturation : linéaire jusqu'à ~13 h (≈ 0,6 de la course), **saturation douce** au-delà, **overdrive** franc en butée (tanh asymétrique léger, constantes dans `Calibration.h`). INSTRUMENT IN (sidechain) arrive au mixeur avec un préampli fixe qui peut écrêter.

---

## 6. Filtre passe-bas ladder

- 4 pôles, −24 dB/oct, ZDF/TPT avec tanh par étage, **saturation de la paire d'entrée** (le ladder grogne quand le mixeur le pousse) et légère asymétrie : **porter `toro/src/dsp/LadderFilter.h`** dans `Source/DSP/Ladder.h`, en l'adaptant : coupure 10 Hz → 20 kHz, CV en volts (1 V/oct).
- **RESONANCE** : auto-oscillation au-delà de ~85–90 % de la course, sinus juste (joue en 1:1), **perte de basses** quand la résonance monte (pas de compensation, comme TORO).
- **KBD TRACK** : OFF / 1:2 / 1:1 (1:1 = 1 V/oct exact).
- **ENV AMT** bipolaire (centre = 0), plus **ENV AMT IN** (−8..+8 V, sommé au knob).
- Coupure = CUTOFF + KBD TRACK × KB CV + ENV AMT × ADSR + CUTOFF AMT × MOD wheel × LFO + CUTOFF IN (±5 V).
- FILTER IN (normalisé sur la sortie du mixeur), FILTER OUT (10 V crête à crête).

---

## 7. Enveloppe ADSR

ATTACK, DECAY, RELEASE : **~2 ms → ~13 s**. Courbe du knob calée sur des mesures publiées (enveloppe de la même famille : 9 h ≈ 0,7 s, 12 h ≈ 2,2 s, 17 h ≈ 13,3 s, presque rien d'utile entre 2 et 30 ms en bas de course) ; on applique la même loi à DECAY et RELEASE (hypothèse H6) ; SUSTAIN 0..100 %. Attaque « RC » vers une cible au-dessus du maximum (courbe analogique). TRIGGER IN : gate au-dessus de +1,2 V (hystérésis), normalisé sur le GATE du clavier/arp/seq. Sorties **+ENV** (0 → +8 V, hypothèse H7) et **−ENV** (inversée).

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

- **RATE** : 20 → 280 BPM en interne ; **swing** (défaut 50 %) ; synchronisé (DAW, horloge MIDI, TAP ou CLOCK IN), RATE choisit une **division** (noires, croches… pointées ; SHIFT = triolets). Transport arrêté : horloge interne.
- **MODE** : ARP / SEQ / REC. **DIRECTION** : ORDRE (ordre de jeu / début→fin), AVANT-ARRIÈRE, ALÉATOIRE. **OCT / SEQ** : en ARP, 1 à 3 octaves ; en SEQ/REC, choix de la séquence 1, 2 ou 3.
- **PLAY / HOLD / TAP**, qui deviennent **TIE / REST / ACCENT** en REC.
- **ARP** : notes tenues, dans l'ordre de jeu ; HOLD garde le motif, une note jouée pendant qu'une autre est tenue s'ajoute, une note après relâchement complet démarre un nouveau motif.
- **SEQ** : 3 séquences de **256 pas** max (note, rest, tie, accent) ; **transposition** par la note jouée ; legato (notes chevauchées) et ties respectés ; **REC à l'arrêt** = efface et réenregistre, **REC en lecture** = remplace pas à pas en direct.
- **Accent** : enveloppe rapide (attaque et release courts) sur **KB VEL OUT** pendant la lecture du séquenceur.
- Sorties GATE OUT (+8 V), KB OUT (1 V/oct, −5..+5 V ou 0..+10 V selon réglage), KB VEL OUT (0..+5 V). Entrées **CLOCK IN** (mode horloge avec PPQN 1..12, 24 ou 48, défaut 4, ou avance pas à pas), **ON/OFF IN** (> 2,5 V = joue), **RESET IN** (> 2,5 V = retour au début). Sortie **CLOCK OUT** (PPQN réglable, défaut 4 ; seulement pendant la lecture, ou toujours).
- Options du firmware reprises : répétition des extrémités en aller-retour, changement de séquence différé, remise à zéro du temps sur nouvelle touche.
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
| pitch_wheel | PITCH (miroir pitch bend) | −1..+1 | 0 |
| mod_wheel | MOD (miroir CC1) | 0..1 | 0 |
| hpf_cutoff | HIGH PASS | ~20 Hz–5 kHz | ~100 Hz |
| attenuator | ATTENUATOR | −1..+1 | 0 |
| arp_rate | RATE (arp/seq) | 20–280 BPM / divisions | 120 |
| arp_mode | MODE | arp/seq/rec | arp |
| arp_direction | DIRECTION | order/fwd_bwd/random | order |
| arp_oct_seq | OCT / SEQ | 1/2/3 | 1 |
| arp_play / arp_hold | PLAY / HOLD | off/on | off |
| voice_mode | MODE (MONO / POLY) | mono/poly | mono |
| poly_voices | VOIX | 2..8 | 6 |
| oversampling | (menu) | ×2/×4/×8 | ×4 |

Réglages globaux (state, pas automatisables) : **tous ceux du firmware 1.1.3** (canaux MIDI in/out, horloge MIDI in/out, SPP, filtres MIDI OUT, priorité, plage du pitch bend, mode et PPQN de CLOCK IN, PPQN et mode de CLOCK OUT, plages KB OUT et KB VEL OUT, LOCAL, type de glide, gated glide, legato glide, multi trig et sa vitesse, plage FREQUENCY d'OSC 2, pitch variance, transposition, swing, options du séquenceur), plus drift on/off et suréchantillonnage.

---

## 15. Interface (réplique du panneau, édition noire)

Référence visuelle : photos de l'édition noire (photo fournie par Gaby, copiée dans `docs/reference/panel_black.png`, gitignoré). Le rendu doit se confondre avec le hardware vu de face, à l'exception du nom et du logo.

### 15.1 Disposition (identique au hardware)
- **Rangée de modules**, de gauche à droite et dans les mêmes proportions : ARP/SEQ | MODULATION | OSCILLATORS (1 et 2) | MIXER | UTILITIES | FILTER | ENVELOPE (avec le fader vertical SUSTAIN) | OUTPUT, avec SPRING REVERB sous OUTPUT. Chaque module dans son cadre à liseré gris clair et coins arrondis, titre centré en haut.
- **Jacks au-dessus des knobs**, à la même place que sur le hardware, libellés en petites capitales, **sorties dans un cartouche inversé** (fond clair, texte noir) comme sur l'original.
- **Bandeau du nom** sous les modules : « GRANDMOTHERZ » avec le même traitement que l'original (première moitié pleine, seconde en clair), suivi de « SEMI-MODULAR ANALOG SYNTHESIZER » ; à droite, pas de logo.
- **Main gauche** : knob GLIDE, trois **boutons carrés rouges** PLAY / HOLD / TAP (libellés TIE / REST / ACCENT et SHIFT au-dessus), et les **deux molettes blanches** PITCH et MOD, verticales, à crans visibles. PITCH revient au centre quand on la lâche.
- **Pas de clavier** dans le plugin (décision de Gaby, 10/12/2026) : on joue depuis la DAW ou un clavier MIDI. À la place du clavier, à droite de la main gauche : la **rangée arrière** (FINE TUNE, CLOCK IN, ON/OFF IN, RESET IN, CLOCK OUT, EURORACK OUT, REVERB OUT, INSTRUMENT IN), dans le même style que le panneau.

### 15.2 Style
- Panneau **noir mat** légèrement texturé, flancs noirs (pas de bois). Sérigraphie **gris clair**, graduations autour des knobs (ticks, « 20Hz / 200Hz / 2kHz / 20kHz » autour du CUTOFF, symboles de formes d'onde autour des sélecteurs), comme l'original.
- **Knobs** noirs à jupe striée et index blanc, deux tailles (gros CUTOFF). Sélecteurs à levier (MODE, DIRECTION, OCT/SEQ, KBD TRACK, VCA MODE) dessinés comme des inverseurs métalliques. Fader SUSTAIN à graduations.
- **Rouge** pour les boutons PLAY/HOLD/TAP et SYNC (allumé = rouge vif, éteint = rouge sombre) et pour les LEDs de RATE.
- **Câbles** de patch blancs et souples avec fiches 3,5 mm, comme sur la photo ; autres couleurs en option dans le menu.
- **Typo** : sans-serif géométrique pour le nom et les libellés, au plus proche de la sérigraphie d'origine. Pas de police propriétaire embarquée : on compare 3 polices libres (OFL) côte à côte avec la photo, et Gaby choisit.
- Rendu vectoriel (aucune photo du hardware dans le plugin), redimensionnable, net en Retina. Un seul thème : le noir.

## 16. Phases et critères d'acceptation

0. **Spec** (ce document) validée par Gaby.
1. **Squelette** : repo `grandmotherz/` (git local, sans remote), CMake + presets (debug, tests, asan, release), code plugin `Gmtz`, fabricant `Rwps`, copie des outils (rendu, analyse, pluginval). Critère : chargé dans Ableton, `auval -v aumu Gmtz Rwps` et pluginval 5 OK.
2. **Voix** : pile de notes, allocateur de voix MONO/POLY (une voix par note, testé dès le squelette), glide, VCO, bruit, mixeur, ladder, ADSR, VCA 3 modes, HPF et atténuateur, normalisations en dur. Critère : patch init qui sonne sans câble ; tests 1 V/oct à ±3 cents sur 6 octaves, sync, auto-oscillation accordée, perte de basses mesurée, ADSR. **Checkpoint d'écoute.**
3. **Modulation et jeu** : LFO, S/H, MOD wheel, pitch bend, KB VEL, legato glide. **Checkpoint.**
4. **Spring reverb**. Critère : rendus sur percussions, basses et clics comparés à des enregistrements de cuves. **Checkpoint.**
5. **ARP / SEQ** (tests d'abord). **Checkpoint.**
6. **Patch bay** complète (41 points). Tests : feedback FILTER OUT → LIN FM, S/H → CUTOFF IN, ATT sans câble = +8 V réglable, mult qui somme.
7. **UI** : réplique du panneau noir (§15), capture PNG comparée à la photo de référence, câbles, LEDs, molettes jouables, redimensionnement.
8. **Finitions** : state complet, presets d'usine (~30 : basses, leads, drones dub techno et indus, patchs câblés), menu des réglages globaux, MIDI out et horloge, CPU < 5 % d'un cœur M1 à 48 kHz en ×4, pluginval 10.
9. **Calibration** à l'oreille contre des enregistrements du hardware. **Checkpoint final**, puis release v1.0.

---

## 17. Hypothèses (à isoler dans `Calibration.h`, à valider à l'écoute)

| # | Point | Valeur de départ |
|---|---|---|
| H1 | Glide max (EXP) | ~5 s |
| H2 | Gated glide quand la touche est lâchée | le glide s'arrête net sur la note en cours |
| H3 | Rapport cyclique de l'impulsion étroite | ~10 % |
| H4 | Plage de FREQUENCY en SYNC | 0 → +24 demi-tons |
| H5 | LIN FM | linéaire, pas through-zero |
| H6 | DECAY et RELEASE | même loi que l'ATTACK mesurée (2 ms → 13 s) |
| H7 | Niveau de ±ENV OUT | 0 → ±8 V |
| H8 | Décroissance de la reverb | ~2,5 s |
| H9 | Sens dent de scie / rampe du LFO | scie = descendante, rampe = montante |
| H10 | Plage du HPF | 20 Hz → 5 kHz |
| H11 | Seuil de saturation du mixeur | 0,6 de la course (13 h) |
| H12 | Résonance d'auto-oscillation | 88 % de la course |
| H13 | Course de FINE TUNE | ±1 demi-ton |
| H14 | ENV AMT à fond | +8 octaves (+ENV 8 V en 1 V/oct) |
| H15 | PITCH AMT à fond (MOD à fond) | ±2 octaves, loi quadratique du knob |
| H16 | CUTOFF AMT à fond (MOD à fond) | ±5 octaves (WAVE OUT ±5 V en 1 V/oct) |
| H17 | PULSE WIDTH AMT à fond (MOD à fond) | ±45 % de rapport cyclique, butées 5–95 % |
| H18 | Aller-retour des 2 ressorts (écho) | 46 ms et 53 ms |
| H19 | Dispersion des chirps graves | 100 allpass étirés, a = 0,62 / 0,58, transition à 4,3 kHz |
| H20 | Gate de l'ARP / SEQ et horloge interne | gate à 50 % du pas ; horloge interne = 1 pas par battement de RATE |
| H21 | Enveloppe d'accent (KB VEL OUT en lecture) | 0 → +5 V, attaque 1 ms, release 60 ms |
| H22 | KB OUT | après le glide, avec la molette PITCH ; do central = 0 V (+5 V en 0..+10 V) |
| H23 | VCA AMT IN | ENV / KB RLS : niveau × (V / 8), borné 0..1 ; DRONE : V / 8 seul |
| H24 | ENV AMT IN | ±8 V = course entière du knob ENV AMT, sommé, borné aux butées |


Sources des valeurs ajoutées : réglages globaux v1.1.3 (https://back.moogmusic.com/sites/default/files/2021-06/Grandmother_Global_Settings.pdf), mesures d'attaque sur le forum du fabricant (https://forum.moogmusic.com/viewtopic.php?p=186603).
