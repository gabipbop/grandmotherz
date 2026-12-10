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

## ADR-006 — Phase 4 : modulation (10/12/2026)
- `Source/DSP/Lfo.h` : un seul LFO dans `Engine`, commun à toutes les voix (aussi en POLY, §3.5). Sorties en volts
  (WAVE OUT ±5 V). Début de cycle : sinus à 0 V en montée, scie en haut, rampe en bas, carré en haut. Sauts corrigés
  par PolyBLEP (le LFO monte à 1,3 kHz et sert de modulateur FM). RATE IN (1 V/oct) et SYNC IN (front montant
  > 1 V, réarmement sous 0,5 V) prêts pour la patch bay ; 0 V sans câble.
- **S/H** : le manuel dit « au début de chaque cycle » dans la description du module et « à chaque passage à zéro »
  dans la fiche technique. Pour le sinus les deux coïncident (début de cycle = passage à zéro montant) ; on retient
  **une fois par cycle, au début du cycle** (et après chaque reset par SYNC IN, ce que le manuel décrit pour
  déclencher le S/H par un gate). Source : manuel v2, sections MODULATION et spécifications.
- Profondeurs = knob × molette MOD (manuel : à MOD au minimum, aucune modulation). Valeurs max inconnues : H15
  (pitch ±2 octaves, loi quadratique pour un vibrato fin en début de course), H16 (coupure ±5 octaves), H17 (PWM
  ±45 %). PWM ignorée par le triangle et la scie, comme le hardware.
- **Molettes** : `pitch_wheel` (−1..+1) et `mod_wheel` (0..1) sont des paramètres automatisables ; le MIDI (pitch
  bend 14 bits, CC1 + CC33) pilote le moteur directement sans réécrire le paramètre depuis le thread audio. La
  dernière source qui bouge gagne : un paramètre ne s'impose que s'il a changé depuis le bloc précédent. Le miroir
  visuel (molettes animées dans l'UI) lira la valeur du moteur en phase 7. Pitch bend : butées exactes (±1 avec
  8191 vers le haut et 8192 vers le bas). Plage du pitch bend = réglage global (0–12, défaut 2), dans
  `EngineSettings` jusqu'au menu de la phase 8. Le pitch bend agit sur OSC 1 et OSC 2 ; le LFO aussi.
- **Vélocité** : mémorisée par voix à chaque note, lue par `Engine::kbVelOutVolts` (−5..+5 V ou 0..+10 V) ; non
  câblée en interne, comme l'original (testé : le son est identique quelle que soit la vélocité).
- **Aperçu de la patch bay** : `Cables` (seule entrée CUTOFF IN, source S/H ou WAVE OUT) pour le rendu S/H → coupure.
  Sera remplacé par la patch bay de la phase 7 ; non exposé dans l'UI ni dans le state.
- `GmzRender --wav <dossier> [phase]` : scénarios regroupés par phase.

## ADR-007 — Phase 5 : reverb à ressort et chaîne de sortie (10/12/2026)
- **Où** : la reverb et toute la chaîne de sortie (MIX, EURORACK OUT, VOLUME, couplage AC, écrêtage doux) passent
  dans `Engine/OutputStage`, à la **fréquence de base**, après la décimation du ×4. Le moteur rend désormais la somme
  des voix à la sortie du VCA, en volts. Raisons : la cuve ne produit rien au-dessus de ~5 kHz (le ×4 ne lui
  apporte rien), le coût de la dispersion est divisé par 4, et K = fs / (2 fC) reste un petit entier.
  Contrepartie : l'écrêtage doux de sécurité n'est plus suréchantillonné ; il ne doit de toute façon jamais
  s'entendre en jeu normal (coude à 0,85).
- **Modèle** : Välimäki, Parker et Abel, « Parametric spring reverberation effect », JAES 58(7/8), 2010. Par ressort,
  une boucle de chirps graves (100 allpass étirés, passe-bas à fC dans la boucle) et une boucle de chirps aigus
  (60 allpass d'ordre 1 à coefficient négatif, passe-haut à fC, boucle 2,3 fois plus courte, T60 1 s). Sortie prise
  à mi-ligne (trajet d'un bout à l'autre), échos à chaque aller-retour. Gain de boucle calculé depuis le T60 (H8).
  Deux ressorts désaccordés (H18, H19). Pas de multi-tap de « pré-écho » : la boucle suffit à l'écoute ; à revoir en
  phase 9 contre un enregistrement si besoin.
- **Option HQ** : non créée. Le modèle complet (100 allpass par ressort) coûte peu (voir la mesure CPU dans
  `PROGRESS.md`), il n'y a donc rien à dégrader : un seul niveau de qualité, le plus fidèle.
- **MIX** : fondu linéaire sec / mouillé (0 = sec exact, 1 = mouillé seul). REVERB OUT (100 % mouillé) et
  EURORACK OUT (après MIX, couplé AC, avant VOLUME) sont calculés à chaque échantillon dans `OutputFrame`, prêts
  pour la patch bay (phase 7). REVERB IN est normalisé sur la sortie du VCA.
- **Choc** : paramètre `reverb_shock` (booléen automatisable ; chaque passage à « on » fait claquer la cuve) et
  `OutputStage::shock()` pour l'entrée trigger cachée. Bruit large bande décroissant de 4 ms injecté directement
  dans les ressorts.
- `reverb_mix` par défaut à 0,15 (§14) : le patch init a désormais un peu de cuve. Les rendus des phases 3 et 4,
  s'ils sont relancés, l'incluront aussi.
- Test « aucune allocation » : `operator new` remplacé dans l'exécutable de tests, compteur actif seulement pendant
  le traitement.

## ADR-008 — Phase 6 : arpégiateur / séquenceur (10/12/2026)
- **Où** : `Sequencer/ArpSeq` dans `gmz_core`, sans allocation. **Toutes** les touches (MIDI de la DAW) passent par
  lui : à l'arrêt elles vont au moteur telles quelles (et s'enregistrent en REC), en lecture il émet les notes via
  `ArpSink`. Le processor rend le moteur jusqu'à la position de chaque événement (précision à l'échantillon).
- **Horloge** : priorité transport de l'hôte > CLOCK IN > TAP > horloge interne. Avec l'hôte, RATE choisit une
  division (paires, pointées, triolets via `arp_triplet`) et la lecture se cale sur la position ppq. Horloge interne
  = 1 pas par battement de RATE (20–280), H20. Swing appliqué par paires de pas (réglage global, défaut 50 %).
- **SEQ sans touche** : la séquence joue dès PLAY, sans devoir tenir une note (le manuel est ambigu) ; une touche
  la transpose (référence = première note non-silence de la séquence, ou do central en option).
- **CLOCK IN** : 4 PPQN par défaut (spec), alors que le manuel v2 indique 2 ; réglable (`clockInPpqn`). Mode horloge
  (mesure de la période) ou pas à pas (chaque front avance d'un pas). Pas d'horloge MIDI : le transport de la DAW la
  remplace.
- **KB VEL OUT** : en lecture, enveloppe d'accent 0..+5 V (H21) ; sinon la vélocité de la voix, comme avant. Le câble
  KB VEL OUT → CUTOFF IN existe en aperçu dans `Cables` (rendu acid) en attendant la patch bay (phase 7).
- **Boutons** TAP / TIE / REST / ACCENT : paramètres booléens automatisables, action sur le front montant (TAP devient
  ACCENT en REC, comme le panneau).
- **State** : les 3 séquences sont sauvées dans un enfant `SEQUENCES` (texte `note:drapeaux`). Échange avec le thread
  audio par `juce::SpinLock` en try-lock seulement (jamais d'attente côté audio) et un drapeau atomique.
- **POLY** : l'arp reste monophonique et tourne sur les voix (allocation normale du moteur).
