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
  KB VEL OUT → CUTOFF IN existait en aperçu dans `Cables` (rendu acid) ; remplacé par la patch bay (ADR-009).
- **Boutons** TAP / TIE / REST / ACCENT : paramètres booléens automatisables, action sur le front montant (TAP devient
  ACCENT en REC, comme le panneau).
- **State** : les 3 séquences sont sauvées dans un enfant `SEQUENCES` (texte `note:drapeaux`). Échange avec le thread
  audio par `juce::SpinLock` en try-lock seulement (jamais d'attente côté audio) et un drapeau atomique.
- **POLY** : l'arp reste monophonique et tourne sur les voix (allocation normale du moteur).

## ADR-009 — Phase 7 : patch bay (10/12/2026)
- **Source** : `PatchBay` de DÉDALE (`../labrys/plugins/dedale/Source/Patch/PatchBay.h`), copiée et adaptée dans
  `Source/Patch/PatchBay.h` (lecture seule de labrys). Repris : une entrée = un câble, une sortie = plusieurs, une
  entrée lit la dernière valeur de la sortie reliée (feedback à un échantillon), détecteur de gate à hystérésis.
  Ajouté : mults (4 jacks chacun, sorties entrantes sommées, pas de mult vers mult), noms stables des jacks
  (snake_case) pour le state, contexte voix / global (`JackReader`).
- **Topologie et tensions séparées** : `PatchBay` ne contient que les câbles (une trentaine d'octets, copiable entre
  threads) ; les tensions vivent dans le moteur (`OutVolts` global + un par voix).
- **Ordre d'évaluation** à chaque échantillon ×4 : LFO (RATE IN, SYNC IN), ATTENUATOR, HIGH PASS ; puis chaque voix
  dans l'ordre du signal (clavier, OSC, mixeur, enveloppe, filtre, VCA) ; puis réduction des sorties de voix. Une
  entrée qui lit une sortie calculée plus tard voit l'échantillon précédent : aucune boucle ne peut bloquer.
- **POLY (§3.5)** : câble voix → voix lu dans la voix elle-même ; global → voix : même valeur pour toutes ; voix →
  global : somme × 1/√N pour l'audio (OSC 1/2, MIXER, FILTER OUT, même gain que la sortie), dernière voix
  déclenchée pour une CV (GATE, KB, KB VEL, ±ENV).
- **Voix qui tournent** : sans câble, comme avant (son identique au bit près à la v0.6.0). Avec au moins un câble,
  la voix MONO tourne en permanence (les VCO du hardware ne s'arrêtent jamais ; TRIGGER IN ou VCA AMT IN peuvent
  ouvrir le VCA sans touche), et en POLY les voix déjà jouées continuent de tourner.
- **Fréquence de base** : REVERB OUT et EURORACK OUT sont calculés après la décimation ; le moteur les voit avec au
  plus une tranche de retard (16 échantillons, 0,33 ms à 48 kHz). REVERB IN est rendu comme un 2e canal ×4 puis
  décimé avec la sortie du VCA. Le processor travaille donc par tranches de 16 échantillons (MIDI à l'échantillon,
  ARP / SEQ, CLOCK / ON/OFF / RESET IN lus à chaque tranche).
- **TRIGGER IN patché** : l'ADSR (et l'enveloppe KB RLS) suit le câble ; le GATE du clavier ne sert plus qu'au
  glide gaté et à GATE OUT. Débrancher rend l'enveloppe à l'état de la touche.
- **PWM IN** n'agit que sur OSC 1 (manuel) ; avant la phase 7, le champ inutilisé visait les deux OSC.
- **WAVE OUT d'OSC 1/2** : ±5 V sans couplage AC modélisé (pour qu'OSC 1 OUT → OSC 1 IN sonne comme la
  normalisation).
- **MULT** : la spec (somme de toutes les sorties) prime sur la note du manuel (seulement de l'audio couplé AC) :
  le plugin somme aussi des CV, sans danger.
- **State** : enfant `CABLES` (`from` / `to` par nom de jack). Un ancien state sans `CABLES` donne un patch vide ;
  un câble impossible (preset abîmé) est ignoré.
- **Thread** : `connect` / `disconnect` / `unplug` / `setPatch` depuis le message thread ; une copie de référence
  sous `CriticalSection` (jamais prise par le thread audio) et une FIFO (`juce::AbstractFifo`, 32 copies) vers le
  thread audio, qui applique la dernière au début du bloc. FIFO pleine (audio arrêté) : `prepareToPlay` recopie la
  référence.

## ADR-010 — Phase 9 : réglages globaux, MIDI, presets (10/12/2026)
- **Réglages globaux** : une struct `GlobalSettings` (moteur, ARP / SEQ, MIDI, suréchantillonnage) dans le state
  (enfant `SETTINGS`, une propriété nommée par réglage, valeurs bornées à la lecture, défauts du firmware si
  absent). Jamais dans un preset : comme sur le hardware, changer de son ne change pas la configuration. Passage au
  thread audio : copie sous `SpinLock`, try-lock côté audio au début du bloc.
- **Suréchantillonnage** : ×2, ×4 (défaut) ou ×8, changé à chaud en relançant `prepareToPlay` sous
  `suspendProcessing` ; la latence est mise à jour et signalée à l'hôte.
- **Canal MIDI d'entrée** : « tous » par défaut (le firmware écoute le canal 1) : dans une DAW, le canal est déjà
  choisi par la piste et un filtre surprendrait. Canal de sortie : 1 par défaut.
- **Horloge MIDI reçue** : les DAW n'en envoient presque jamais aux plugins (le transport de l'hôte la remplace),
  mais elle est gérée comme sur le hardware : tempo mesuré sur les 24 impulsions par noire, Start (repart du début),
  Continue (garde la position), Stop, SPP. Priorité : transport de l'hôte > CLOCK IN > horloge MIDI > TAP > interne.
- **MIDI OUT** : les notes réellement jouées (clavier à l'arrêt, ARP / SEQ en lecture), les molettes reçues ou
  automatisées, l'horloge (24 PPQN calées sur la position de l'ARP / SEQ, à l'échantillon près dans la tranche) et
  Start / Stop à la mise en route et à l'arrêt de la lecture. Chaque partie se coupe dans les réglages.
- **LOCAL OFF** : le clavier ne joue plus les VCO ni le KBD TRACK, et le GATE n'atteint plus l'ADSR (qui ne suit
  alors que TRIGGER IN) ; KB OUT, GATE OUT, KB VEL OUT et le MIDI OUT restent actifs. Patcher KB OUT → PITCH IN et
  GATE OUT → TRIGGER IN refait le chemin (testé).
- **Presets** : arbre `GRANDMOTHERZ_PRESET` (PARAMS en unités réelles, CABLES, SEQUENCES). Un paramètre absent
  reprend sa valeur par défaut (les presets restent valides quand des paramètres arrivent) ; les boutons à appui
  (TAP, TIE, REST, ACCENT, SHOCK) ne sont jamais sauvés. Un preset sans SEQUENCES garde les séquences en mémoire.
  Presets utilisateur : un fichier XML `.gmzpreset` par preset dans
  `~/Library/Application Support/Raw Powa Studio/GRANDMOTHERZ/Presets` (créé au premier enregistrement),
  suppression vers la corbeille. Presets d'usine écrits en données (`Presets/FactoryPresets.cpp`) ; aucun ne lance
  l'ARP / SEQ tout seul.
- **Programmes de l'hôte** = presets d'usine ; le programme 0 est « Init », le son par défaut (un hôte qui appelle
  `setCurrentProgram(0)` au chargement ne change rien). Le nom du preset courant est gardé dans le state.
- **Code partagé** : sérialisation (séquences, câbles, réglages) sortie du processor dans `State.cpp`.
- **Presets « Patch Sheets »** : recréés d'après les feuilles du manuel (section Presets), qui sont des schémas sans
  valeurs. Ils sont saisis en positions de knob (enfant `KNOBS`, 7 h = 0, 12 h = 0,5, 5 h = 1) : la course de
  chaque paramètre suit déjà celle du panneau (lois exponentielles et loi d'enveloppe H6). On ne convertit donc
  rien à la main, et le preset suit la calibration si elle change en phase 10. Le volume n'est pas indiqué sur
  les feuilles : il est réglé à la mesure. Une séquence d'usine va dans l'emplacement choisi par OCT / SEQ.
- **pluginval 10 en VST3** : le test « Plugin state restoration » échoue au hasard sur des interrupteurs. Ce n'est
  pas l'état du plugin. Les hôtes VST3 de JUCE gardent en cache la valeur brute qu'ils écrivent dans un
  paramètre à crans (0,28 pour un interrupteur que le plugin lit « off »). Le wrapper VST3 de JUCE la garde aussi
  telle quelle (`Param::setNormalized`), et pendant `setState` il ne prévient pas l'hôte (`inSetState`). Preuves
  (10/12/2026) :
  1. Un hôte jetable sur l'hôte VST3 de JUCE 8.0.15 rejoue la séquence du test (valeurs au hasard, sauvegarde,
     autres valeurs, restauration, comparaison) sur 20 tours. Après chaque restauration, nos 47 paramètres
     reviennent exactement à leur valeur sauvée : zéro écart du tour 1 au tour 19. Les seuls écarts viennent de
     valeurs « attendues » encore brutes, lues dans le cache avant toute restauration (tour 0).
  2. Le paramètre Bypass, créé par le wrapper JUCE et pas par nous, échoue exactement de la même façon.
  3. En AU, où l'hôte lit la valeur dans le plugin au lieu d'un cache, pluginval 10 passe entièrement.
  4. Annoncer chaque valeur à l'hôte après `replaceState` ne change rien : la notification est filtrée par
     `inSetState`.
  Pour corriger côté plugin, il faudrait des interrupteurs qui gardent la valeur brute au lieu de 0 / 1 : ce
  serait mentir aux hôtes, qui envoient de toute façon des valeurs à crans. Accepté, sans contournement.

## ADR-011 — Phase 8 : interface à filmstrips (10/12/2026)
- Visuels compilés dans le plugin (`juce_add_binary_data`, cible `GmzUiAssets`) depuis `design/ui-assets`. Le dossier
  est réglable (`GMZ_UI_ASSETS_DIR`) ; sans layout.json, le panneau reste vectoriel au lieu d'échouer.
- Le panneau garde son repère fixe 1200 × 580 ; l'éditeur ajoute la barre de 30 px et met le tout à l'échelle par
  transformation, pour que filmstrips et câbles restent alignés à toutes les tailles.
- État affiché venant du thread audio (molettes suivies en MIDI, LEDs) : atomiques relâchées écrits en fin de bloc,
  lus par un timer à 30 Hz. Câbles : le calque relit `getPatch()` à 20 Hz et ne modifie la patch bay que par
  `connect` / `disconnect` (message thread).
- Les 4 jacks du MULT du panneau = mult 1 du moteur (comme le hardware et le preset Mult Bridge) ; les mults 2 à 4
  du moteur ne sont pas sur le panneau.
- SHIFT (barre du haut) : réglage fin des potards et fonctions secondaires de PLAY / HOLD / TAP. Maj tenue fait le
  même réglage fin. En REC, PLAY / HOLD donnent TIE / REST comme sur le panneau.

