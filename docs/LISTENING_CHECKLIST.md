# Checkpoints d'écoute

Rendus produits par `build/debug/GmzRender --wav renders/<phase>` (WAV 48 kHz / 24 bits stéréo, mono dupliqué,
processor complet avec suréchantillonnage ×4). Le dossier `renders/` n'est pas versionné : relancer la commande pour
régénérer. Pour chaque question, une réponse courte suffit (« ok », « trop », « pas assez », « bizarre à 3 s »…).

## Phase 3 — Voix (10/12/2026) : validée

**Réponse de Gaby (10/12/2026)** : « parfait pour les sons, c'est pile ce que je veux ». Les neuf questions
sont considérées comme « ok » : aucune constante n'est modifiée, les valeurs de `docs/CALIBRATION.md` sont validées
à l'écoute pour la phase 3.

Fichiers dans `renders/phase3/` :

| Fichier | Ce qu'on entend |
|---|---|
| `01_init.wav` | Patch init sans câble (scie 16′ + carré 8′, filtre à 1,2 kHz, ENV AMT +0,4) : do1, sol1, do2, mi♭2 |
| `02_resonance_sweep.wav` | Do grave tenu, deux scies, RESONANCE de 0 à 100 % en 10 s, KBD TRACK 1:1 |
| `03_mixer_drive.wav` | La grave tenu, scie + carré 16′, niveaux du mixeur de 0,2 à 1 en 8 s |
| `04_sync_sweep.wav` | SYNC allumé, OSC 2 en scie seul, FREQUENCY de −1 à +1 en 8 s |
| `05_dub_bass.wav` | Basse dub techno à 120 BPM, filtre bas et résonant, Legato Glide sur les notes liées |
| `06_poly_chord.wav` | Mode POLY : do mineur 9 puis la♭ maj7, attaques et releases lentes |

Questions :

1. **Init** : le patch par défaut a-t-il ce côté « gros et chaud » attendu ? Le niveau de sortie te va-t-il (crête
   vers −8 dBFS) ?
2. **Attaque** : à 5 ms, l'attaque claque-t-elle juste ce qu'il faut, ou entends-tu un clic ?
3. **Résonance** (02) : les basses s'amincissent-elles de façon crédible quand la résonance monte ? L'auto-oscillation
   arrive-t-elle au bon endroit de la course (vers 88 %, soit vers 9,3 s dans le fichier) ?
4. **Mixeur** (03) : la saturation commence-t-elle trop tôt, trop tard ou au bon moment (13 h ≈ 4,5 s dans le fichier) ?
   Le haut de course grogne-t-il assez, ou trop ?
5. **Sync** (04) : le balayage sonne-t-il comme un sync dur analogique, sans sifflements ni « grésillement » numérique
   dans les aigus ?
6. **Dub** (05) : le glide sur les notes liées a-t-il la bonne vitesse ? La basse a-t-elle assez de poids sous le
   filtre fermé ?
7. **POLY** (06) : l'accord est-il vivant (léger battement entre voix) sans sonner faux ? Le niveau de l'accord
   est-il équilibré par rapport aux notes seules ?
8. **Aliasing** : entends-tu des fréquences parasites qui descendent quand la hauteur monte, dans 04 ou 03 ?
9. **Général** : quelque chose sonne-t-il « plugin » plutôt qu'« analogique » ? Si oui, où (fichier et seconde) ?

## Phase 4 — Modulation (10/12/2026) : validée

**Réponse de Gaby (10/12/2026)** : « très bien pour les nouveaux rendus ». Les huit questions sont considérées
comme « ok », profondeurs H15 à H17 comprises : aucune constante modifiée.

Fichiers dans `renders/phase4/` (`build/debug/GmzRender --wav renders/phase4 4`) :

| Fichier | Ce qu'on entend |
|---|---|
| `07_vibrato_wheel.wav` | Lead mi3, LFO sinus 5,5 Hz, PITCH AMT 0,25 : molette MOD de 0 à 1 (0,5 → 4,5 s), retombe à 0,3, puis pitch bend +2 demi-tons (6 → 8 s) |
| `08_dub_wobble.wav` | Basse dub 120 BPM, LFO sinus en croches pointées sur la coupure (CUTOFF AMT 0,55), puis RATE ×3 à 4 s |
| `09_slow_pwm.wav` | Deux carrés (8′ et 16′), PWM lente à 0,4 Hz, PULSE WIDTH AMT 0,9 |
| `10_sample_hold_cutoff.wav` | S/H → CUTOFF IN (câble simulé), LFO 8 Hz, résonance 0,72, croches de basse |
| `11_audio_rate_fm.wav` | LFO sinus en audio sur la hauteur d'un triangle : RATE de 30 Hz à 1,3 kHz (0,5 → 6,5 s), puis PITCH AMT de 0,15 à 0,6 à 220 Hz |

Questions :

1. **Vibrato** (07) : la profondeur monte-t-elle de façon naturelle avec la molette ? À 0,25 de PITCH AMT et MOD à fond
   (≈ ±1,5 demi-ton), le vibrato est-il trop large, ou la loi du knob (quadratique, H15) te semble-t-elle juste ?
2. **Pitch bend** (07) : la montée de +2 demi-tons est-elle propre, sans marches ?
3. **Wobble** (08) : le balayage du filtre est-il assez profond et rond ? Le passage en wobble rapide à 4 s claque-t-il
   comme attendu, sans clic ?
4. **PWM** (09) : le chorus de la PWM lente est-il riche, sans « trou » ni claquement aux butées (5 / 95 %) ?
5. **S/H** (10) : les pas de coupure sont-ils nets et bien aléatoires ? Le rythme (un pas par cycle) est-il celui
   attendu ?
6. **FM** (11) : quand le LFO monte en audio, entends-tu les bandes latérales métalliques attendues, sans grésillement
   numérique ? Le haut de course (1,3 kHz) va-t-il assez loin ?
7. **Profondeurs max** (H15–H17) : PITCH ±2 octaves, CUTOFF ±5 octaves, PWM ±45 % à fond : trop, pas assez ?
8. **Général** : quelque chose sonne-t-il « plugin » plutôt qu'« analogique » ? Où (fichier et seconde) ?

## Phase 5 — Reverb à ressort (10/12/2026) : validée

**Réponse de Gaby (10/12/2026)** : « je valide la reverb !! ». Les neuf questions sont considérées comme « ok » :
H8 (T60 2,5 s), H18 (échos 46 / 53 ms), H19 (dispersion) et le niveau du mouillé sont validés tels quels.

Fichiers dans `renders/phase5/` (`build/debug/GmzRender --wav renders/phase5 5`) :

| Fichier | Ce qu'on entend |
|---|---|
| `12_spring_hits.wav` | MIX 0,4 : quatre coups de bruit (« snare », 0,25 → 3,25 s) puis quatre clics très courts (4,25 → 7,25 s), queue libre jusqu'à 9,5 s |
| `13_dub_bass_reverb.wav` | La basse dub de la phase 3 (05), MIX 0,3 |
| `14_poly_chord_reverb.wav` | L'accord POLY de la phase 3 (06), MIX 0,35 |
| `15_tank_shock.wav` | Choc de la cuve à vide à 0,5 s et 3 s, puis note grave tenue (5 s) et choc pendant la note (6 s), MIX 0,5 |
| `16_full_wet_melody.wav` | Mélodie de lead, MIX à fond : la cuve seule, sans le son direct (VOLUME 0,5) |

Questions :

1. **Boing** (12) : les clics font-ils le « boing » métallique typique d'une cuve, avec les chirps qui « gouttent » ?
   Trop, pas assez ?
2. **Décroissance** (12, de 7,3 à 9,5 s) : la queue (T60 ≈ 2,5 s, H8) est-elle trop longue, trop courte ?
3. **Écho du ressort** (12) : entends-tu le flutter des allers-retours (46 et 53 ms, H18) ? Trop régulier, trop
   présent ?
4. **Couleur** : la cuve est-elle assez sombre et « mono » (rien au-dessus de ~5 kHz), ou trop terne ?
5. **Dub** (13) : à MIX 0,3, la basse garde-t-elle son poids ? La cuve brouille-t-elle trop le bas ?
6. **Accord** (14) : la cuve flatte-t-elle les accords, ou entends-tu des résonances métalliques gênantes ?
7. **Choc** (15) : le claquement ressemble-t-il à une cuve qu'on cogne ? Trop fort, trop long ?
8. **MIX à fond** (16) : sans le son direct, la mélodie reste-t-elle lisible ? Le niveau du mouillé (même RMS que le
   sec) te va-t-il ?
9. **Général** : quelque chose sonne-t-il « reverb numérique » plutôt que « ressort » ? Où (fichier et seconde) ?

## Phase 6 — ARP / SEQ (10/12/2026) : validée

**Réponse de Gaby (10/12/2026)** : « ça a l'air good ». Les questions sont considérées comme « ok » : H20, H21,
swing, transposition immédiate et horloge interne à 1 pas par battement restent tels quels.

Fichiers dans `renders/phase6/` (`build/debug/GmzRender --wav renders/phase6 6`) :

| Fichier | Ce qu'on entend |
|---|---|
| `17_arp_up_3oct_sync.wav` | ARP en ordre de jeu sur 3 octaves, synchro sur le transport à 120 BPM en doubles croches, accord de do mineur 7 tenu |
| `18_arp_random_hold.wav` | ARP aléatoire, HOLD, 2 octaves : accord joué puis lâché (le motif continue), nouvel accord à 4 s |
| `19_acid_seq.wav` | Séquence de 16 pas à 128 BPM : legato + glide, ties, silences, accents (câble KB VEL OUT → CUTOFF IN simulé) |
| `20_seq_transposed.wav` | Séquence de 8 pas en croches, transposée par la note jouée : do, puis fa (4 s), puis sol (6 s) |
| `21_swing.wav` | ARP à l'horloge interne, 150 pas/min, swing 62 % |

Questions :

1. **Calage** (17) : les notes tombent-elles pile sur la grille à 120 BPM ? La montée sur 3 octaves repart-elle bien
   en bas sans accroc ?
2. **Longueur des notes** (17, 18) : le gate fait 50 % du pas (H20). Trop staccato, trop lié ?
3. **HOLD** (18) : le motif continue-t-il naturellement après le lâcher, et le nouvel accord le remplace-t-il comme
   tu l'attends ?
4. **Acid** (19) : le glide entre les notes liées, les ties et les accents sonnent-ils « 303 / Grandmother » ? Les
   accents (enveloppe 1 ms / 60 ms, H21, envoyée sur la coupure) sont-ils assez marqués, trop ?
5. **Transposition** (20) : la séquence suit-elle bien la note jouée (référence = première note de la séquence) ?
   Préfères-tu que la transposition attende la fin de la séquence plutôt que de changer tout de suite ?
6. **Swing** (21) : 62 % groove-t-il, ou les pas impairs traînent-ils trop / pas assez ?
7. **Horloge interne** : 1 pas par temps de RATE (150 = 150 pas par minute, H20). Ça te paraît logique, ou tu
   préfères que RATE soit un tempo en noires avec des doubles croches ?
8. **Général** : un clic, une note collée ou un décalage ? Où (fichier et seconde) ?

## Phase 7 — Patch bay (10/12/2026) : validée

**Réponse de Gaby (10/12/2026)** : « ça sound very good ». Les questions sont considérées comme « ok » : H22, H23
(trémolo jusqu'au silence) et H24 restent tels quels.

Fichiers dans `renders/phase7/` (`build/debug/GmzRender --wav renders/phase7 7`) :

| Fichier | Câbles | Ce qu'on entend |
|---|---|---|
| `22_filter_out_lin_fm.wav` | FILTER OUT → LIN FM IN | Feedback : OSC 2 modulé par le filtre, la coupure monte de 200 Hz à 3 kHz sur chaque note |
| `23_sample_hold_cutoff.wav` | S/H OUT → CUTOFF IN | Coupure au hasard à 8 Hz, résonance haute, croches de basse (MOD à 0) |
| `24_two_filters_series.wav` | FILTER OUT → HPF IN, HPF OUT → VCA IN | Ladder puis HIGH PASS en série : le HPF monte de 40 Hz à 2 kHz et redescend |
| `25_acid_accent_cutoff.wav` | KB VEL OUT → CUTOFF IN | La séquence acid de la phase 6, accents par le vrai câble |
| `26_am_lfo_vca.wav` | LFO WAVE OUT → VCA AMT IN | Trémolo à 3 Hz qui monte jusqu'à 220 Hz (AM, bandes latérales) |

Questions :

1. **FM par le filtre** (22) : le grognement puis le côté métallique te parlent-ils ? Trop sale, pas assez ?
2. **S/H** (23) : identique à l'aperçu de la phase 4 (normal : même câble) ; rien à redire ?
3. **Filtres en série** (24) : le passe-bande sonne-t-il comme un HPF 6 dB/oct derrière le ladder ?
4. **Accents** (25) : comme en phase 6 ?
5. **AM** (26) : le trémolo coupe à fond dans le creux (VCA AMT IN : 0 V ou négatif = silence, H23). Préfères-tu un
   trémolo qui ne descend pas jusqu'au silence (il faudrait alors passer par l'ATTENUATOR) ?
6. **Général** : un clic, un souffle ou une instabilité quelque part ? Où (fichier et seconde) ?
