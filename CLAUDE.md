# GRANDMOTHERZ — instructions pour Claude Code

Réplique **la plus fidèle possible** d'un synthé semi-modulaire analogique monophonique (Moog Grandmother), en
VST3/AU/Standalone (JUCE 8, C++20, CMake). Usage **strictement perso** de Gaby. Spec complète et source de vérité :
[docs/SPEC_GRANDMOTHERZ.md](docs/SPEC_GRANDMOTHERZ.md). État courant : [docs/PROGRESS.md](docs/PROGRESS.md).

## Règles non négociables
- Fidélité d'abord : chaque réglage, sélecteur, point de patch (41 + 4 mults) et réglage global du firmware 1.1.3.
  Le mode MONO doit rester le comportement du hardware ; le mode POLY est une extension (§3.5).
- Interface = réplique du panneau de l'édition noire (§15), avec **GRANDMOTHERZ** à la place du nom et **aucun logo
  ni nom Moog**. Pas de clavier dans l'UI. Aucune photo du hardware dans le plugin (tout est dessiné).
- Les manuels de `docs/reference/` (gitignoré) servent à comprendre, jamais à recopier.
- Doute sur le comportement d'origine : vérifier dans le manuel (`grep` sur le `.txt`), noter la conclusion et sa
  source dans `docs/DECISIONS.md`. Valeur incertaine : constante dans `Source/Calibration.h` + ligne dans le tableau
  des hypothèses (§17).
- Git local **sans remote** : ne rien pousser nulle part sans l'accord de Gaby.
- Code repris de DÉDALE (`../labrys`) ou TORO (`../toro`) : on copie et on adapte, jamais de dépendance entre repos,
  et on note la source dans `DECISIONS.md`. On ne modifie jamais ces deux projets.

## Commandes
```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug    # boucle normale (installe les plugins)
cmake --preset tests && cmake --build --preset tests && ctest --preset tests    # strict (-Werror), avant commit
cmake --preset asan && cmake --build --preset asan && ctest --preset asan       # ASan + UBSan
cmake --preset release && cmake --build --preset release && ctest --preset release
git ls-files '*.cpp' '*.h' | xargs clang-format -i
tools/pluginval.sh build/release/Grandmotherz_artefacts/Release/VST3/Grandmotherz.vst3 10
auval -v aumu Gmtz Rwps
build/debug/GmzRender --ui renders/ui                                           # capture PNG du panneau
```
Dépendances `FetchContent` à tag figé : JUCE 8.0.15, Catch2 v3.8.1, pluginval v1.0.4.

## Conventions de code
- Logique pure (DSP, notes et voix, séquenceur, patch bay, moteur) dans `gmz_core`, **sans include JUCE**.
- Chaque module DSP : `prepare(sampleRate, maxBlock)`, `reset()`, `processSample(...)`, testé isolément.
- Tensions internes en **volts** (1.0f = 1 V, 1 V/oct, do central = 0 V). Audio ±5 V en interne, ±1.0 en sortie.
- Thread audio : zéro allocation, zéro lock, zéro log. UI ↔ audio par `std::atomic` / `juce::AbstractFifo`.
- IDs APVTS en `snake_case`, jamais renommés après la v1. Zéro warning. Style `.clang-format`.

## Boucle de travail par tâche
1. Relire la section de spec + `PROGRESS.md`. 2. Écrire le plan dans `PROGRESS.md`. 3. Tests d'abord pour toute
logique pure. 4. Implémenter, refactorer. 5. Build debug + release, zéro warning. 6. `ctest` + preset `asan`.
7. Vérification audio objective (rendus WAV, mesures). 8. pluginval 5 (10 en fin de phase) + `auval`.
9. Commit (Conventional Commits en français), puis `PROGRESS.md`, `CHANGELOG.md`, `DECISIONS.md`.
Une branche par phase (`phase-3-voix`…), merge dans `main` en local après validation de Gaby.
Checkpoints d'écoute (phases 3, 4, 5, 6, 10) : rendus WAV + questions dans `docs/LISTENING_CHECKLIST.md`.
À chaque fin de phase (demande de Gaby, 10/12/2026) : refaire la capture du panneau (`GmzRender --ui renders/ui`)
et l'ouvrir dans Aperçu avec le dossier des WAV.
Si une étape échoue deux fois pour la même raison : s'arrêter, résumer dans `PROGRESS.md`, demander à Gaby.
