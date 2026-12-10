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
