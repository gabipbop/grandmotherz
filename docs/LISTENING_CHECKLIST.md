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
