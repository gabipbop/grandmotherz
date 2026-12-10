# Rendu 3D du panneau et visuels de l'interface

Tout est modélisé de façon procédurale dans Blender (aucune photo ni image d'un autre produit
dans les fichiers produits, aucun logo). Les positions des commandes ont été relevées sur la photo de
référence de Gaby, dans le repère « photo » déjà utilisé par `Source/UI/Panel.cpp` (1 px photo = 1 mm).

Blender 5.3 est installé par Homebrew (`brew install --cask blender`). Binaire :
`/Applications/Blender.app/Contents/MacOS/Blender`.

## Fichiers

| Fichier | Rôle |
|---|---|
| `scene.py` | Toute la scène : matériaux (acier brossé, alu tourné…), pièces (potards, sélecteurs, jacks, inverseurs, bouton, LED, fader), disposition des 9 modules, éclairage. |
| `filmstrips.py` | Export des visuels de l'UI vers `design/ui-assets/` (s'appuie sur `scene.py`). |
| `render_full_acier.png` | Rendu de présentation du panneau complet. |
| `render_knobs_acier.png` | Gros plan des potards (validés par Gaby le 10/12/2026, à retravailler plus tard). |

## Commandes (depuis la racine du repo)

```bash
B=/Applications/Blender.app/Contents/MacOS/Blender
$B -b -P design/3d-test/scene.py                    # panneau complet, ~3 min
$B -b -P design/3d-test/scene.py -- --knobs         # gros plan des potards, ~8 min (1024 échantillons)
$B -b -P design/3d-test/scene.py -- --preview       # aperçu demi-résolution, ~30 s
$B -b -P design/3d-test/filmstrips.py               # visuels de l'UI, ~35 min
$B -b -P design/3d-test/filmstrips.py -- --quick    # même chose avec peu d'images, ~3 min (test du pipeline)
```

Options de `scene.py` : `--flat` (caméra pile de face, sans la plongée de 14°), `--alu` (alu noir au lieu
de l'acier brossé).

## Visuels de l'UI (`design/ui-assets/`)

Toutes les tailles sont dans le repère de `Panel.cpp` (`baseWidth` 1200 × `baseHeight` 580 px @1x),
à raison de 1180 / 815 ≈ 1,448 px UI par mm. Chaque visuel existe en `@1x` et `@2x` (Retina) ;
le `@1x` est le `@2x` réduit de moitié.

### Fond : `panel_bg@1x.png` (1180 × 405) / `panel_bg@2x.png` (2360 × 810)

Acier brossé, cadres des modules, sérigraphie (graduations, libellés, arcs « − 0 + », liens), jacks
(fixes) et bandeau GRANDMOTHERZ. **Sans** les pièces mobiles. À dessiner en `(10, 10)`, soit la zone
des modules et du bandeau de `Panel.cpp`. La main gauche et la rangée arrière restent dessinées en
vectoriel par `Panel.cpp` pour l'instant.

### Filmstrips

PNG verticaux, **image 0 en haut**, images carrées accolées sans marge, fond transparent avec l'ombre
portée de la pièce sur le panneau. Rendues avec la même lumière que le fond, caméra orthographique en
légère plongée (14°) pour montrer le volume.

| Fichier | Images | Taille d'une image @1x / @2x | Contenu |
|---|---|---|---|
| `knob` | 128 | 69 / 138 px | potard standard, de −150° à +150° (0° = midi, sens horaire) |
| `knob_big` | 128 | 96 / 192 px | gros potard (CUTOFF), même course |
| `selector` | 61 | 58 / 116 px | sélecteur à bec (OCTAVE, WAVEFORM), de −60° à +60° par pas de 2° |
| `toggle` | 3 | 58 / 116 px | inverseur : gauche, centre, droite |
| `button` | 2 | 58 / 116 px | bouton rouge (SYNC) : éteint, allumé |
| `led` | 2 | 12 / 24 px | LED rouge : éteinte, allumée |
| `fader_cap` | 1 | 58 / 116 px | capuchon du fader SUSTAIN |

Les valeurs exactes (nombre d'images, tailles) sont aussi écrites dans `layout.json` → `strips`.

### `layout.json`

- `panel_bg` : fichier, position et taille du fond.
- `strips` : pour chaque filmstrip, le nombre d'images, la taille d'une image @1x et @2x, la course
  (`sweep_deg`) ou l'ordre des états (`order`).
- `controls` : une entrée par commande posée (potards, sélecteurs, inverseurs, bouton, LED, fader,
  jacks) avec `x`, `y` = **centre** de la commande en px UI @1x, le filmstrip à utiliser (`strip`), et
  selon le type : `default_deg`, `positions_deg` et `labels` (sélecteurs), `positions` (inverseurs),
  `top_y` / `bottom_y` (fader), `output` (jacks, pour les câbles).

### Utilisation côté JUCE

- Dessiner l'image `i` du filmstrip centrée sur `(x, y)` de la commande, dans le repère de base, puis
  laisser la transformation d'échelle de `Panel` s'appliquer. Prendre le `@2x` dès que l'échelle
  d'affichage dépasse 1.
- Potards : `i = round(t × (frames − 1))`, avec `t` = position normalisée 0..1 du paramètre sur la course
  −150°..+150°.
- Sélecteurs : `i = round((angle + 60) / 120 × (frames − 1))`, avec `angle` pris dans `positions_deg`.
- Fader : centre du capuchon en `y = bottom_y + (top_y − bottom_y) × valeur`.
- `check_composite@2x.png` montre le résultat attendu (chaque pièce posée à sa valeur par défaut sur le
  fond). Il est régénéré à chaque export et sert à vérifier l'alignement.

## À savoir

- Après une modification de `scene.py` (forme d'un potard, matériau, position), relancer
  `filmstrips.py` pour régénérer tout `design/ui-assets/` d'un coup.
- Les fichiers `.blend` produits à côté des rendus sont des sauvegardes de la scène, utiles pour ouvrir
  la scène dans Blender ; ils sont lourds et inutiles au build.
- Les câbles de patch ne sont pas dans ces visuels : ils restent à dessiner par l'UI.
