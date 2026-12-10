# Calibration

Constantes incertaines du son, toutes dans [`Source/Calibration.h`](../Source/Calibration.h). Chaque ligne dit d'où
vient la valeur et comment la vérifier. On les ajuste à l'écoute (checkpoints) puis contre des enregistrements du
hardware (phase 9). Hypothèses numérotées : §17 de la spec.

**Checkpoint de la phase 3 (10/12/2026)** : Gaby a validé à l'écoute les six rendus de `renders/phase3/`
(« parfait pour les sons, c'est pile ce que je veux »). Toutes les valeurs ci-dessous sont donc **validées à
l'oreille** en l'état ; elles restent à confronter au hardware en phase 9.

| Constante | Valeur | Origine | Comment la vérifier |
|---|---|---|---|
| `glideMaxSeconds` | 5 s | H1 | glide à fond sur une octave, mesurer la durée |
| `glideMinSeconds` | 1 ms | loi du knob (log 1 ms → 5 s) | à l'oreille : le début de course doit déjà lisser |
| `fineTuneSemitones` | ±1 demi-ton | H13 | course mesurée du FINE TUNE du hardware |
| `pitchVarianceMaxCents` | 40 cents | réglages globaux v1.1.3 | — (documenté) |
| `narrowPulseWidth` | 10 % | H3 | single-cycle enregistré, rapport cyclique |
| `minPulseWidth` / `maxPulseWidth` | 5 % / 95 % | §4 | — |
| `osc2RangeSemitones` | ±7 | manuel (défaut du réglage global) | — |
| `osc2SyncRangeSemitones` | 0 → +24 | H4 | balayage SYNC du hardware, harmoniques en fin de course |
| `linFmIndexPerVolt` | 0,2 / V | H5 | FM avec une CV connue (phase 7) |
| `triangleBulge` | 0,06 | §4 « triangle un peu bombé » | spectre harmoniques 1–20 (phase 9) |
| `vcoBandwidthHz` | 16 kHz | §4 coins arrondis | spectre de la scie au-dessus de 10 kHz |
| `vcoAcCouplingHz` | 6 Hz | §4 couplage AC | tilt du carré à 30 Hz |
| `driftCents` / `driftSeconds` | 2,5 cents / 1,5 s | §4 drift léger | battement de deux voix à l'unisson |
| `mixerLinearTravel` | 0,6 (13 h) | H11 | un VCO seul, monter le niveau, repérer le début de la saturation |
| `mixerSaturationSoftness` | 0,8 | à l'oreille (rendu 03) | rendu `03_mixer_drive` |
| `mixerAsymmetry` | 0,08 | §5 « tanh asymétrique léger » | harmonique 2 du mixeur saturé |
| `noiseLevelVolts` | 3 V | à l'oreille | niveau du bruit face à un VCO |
| `cutoffMinHz` / `cutoffMaxHz` | 10 Hz / 20 kHz | §6 | — |
| `selfOscTravel` | 88 % | H12 | position de RESONANCE où le filtre se met à chanter |
| `maxFeedback` | k = 5 | repris de TORO | amplitude de l'auto-oscillation |
| `ladderInputVolts` | 5 V | à l'oreille | grognement du filtre avec le mixeur poussé |
| `envAmtOctaves` | 8 octaves | H14 | ENV AMT à fond, coupure basse, mesurer le balayage |
| `envLawTravel` / `envLawSeconds` | 2 ms, 0,7 s (9 h), 2,2 s (12 h), 13,3 s (17 h) | mesures publiées (forum du fabricant), H6 pour DECAY et RELEASE | mesurer DECAY et RELEASE sur le hardware |
| `envPeakVolts` | 8 V | H7 | +ENV OUT (phase 7) |
| `multiTrigFastSeconds` / `Slow` | 4 ms / 20 ms | §3.1 | — |
| `hpfMinHz` / `hpfMaxHz` | 20 Hz / 5 kHz | H10 | course du HIGH PASS |
| `attenuatorNormalVolts` | +8 V | manuel (entrée normalisée) | — |
**Checkpoint de la phase 4 (10/12/2026)** : rendus `renders/phase4/` validés par Gaby (« très bien »), y compris
les profondeurs H15 (pitch ±2 octaves, loi quadratique), H16 (coupure ±5 octaves) et H17 (PWM ±45 %).

| `lfoRateMinHz` / `lfoRateMaxHz` | 0,07 Hz / 1,3 kHz | manuel | — (testé) |
| `lfoPeakVolts` | 5 V | manuel (WAVE OUT 10 V c. à c., S/H ±5 V) | — |
| `lfoSyncThresholdVolts` | 1 V (réarmement sous 0,5 V) | §10 | — |
| `lfoPitchMaxOctaves` / `lfoPitchAmtExponent` | ±2 octaves, loi quadratique | H15 | PITCH AMT et MOD à fond, mesurer l'excursion d'un VCO |
| `lfoCutoffMaxOctaves` | ±5 octaves | H16 | CUTOFF AMT à fond, résonance haute, suivre la note du filtre |
| `lfoPwMaxSwing` | ±45 % | H17 | carré + PW AMT à fond, regarder les butées |
| `pitchBendDefaultSemitones` | 2 demi-tons (0–12) | réglage global v1.1.3 | — (testé) |
| `wheelSmoothingSeconds` | 2 ms | sécurité (pas MIDI) | molette PITCH lente : pas de marches audibles |
| `kbVelRangeVolts` | 10 V (−5..+5 ou 0..+10) | manuel | — |
**Checkpoint de la phase 5 (10/12/2026)** : reverb validée par Gaby (« je valide la reverb !! ») : H8, H18, H19 et
`springWetGain` restent tels quels.

| `springT60Seconds` | 2,5 s | H8 | enregistrement de la cuve sur un clic, courbe de Schroeder (testé : 2,49 s) |
| `springDelaySecondsA` / `B` | 46 / 53 ms | H18 | écart entre les échos sur un clic |
| `springTransitionHz` | 4,3 kHz | H19 | spectrogramme d'un clic : fin des chirps graves |
| `springDispersionA` / `B` | 0,62 / 0,58 | H19 | pente des chirps (testé : 3 kHz arrive 13 ms après 400 Hz) |
| `springLowSections` | 100 | Välimäki et al. 2010 | longueur des chirps |
| `springHighSections` / `springHighDispersion` | 60 / −0,6 | Välimäki et al. 2010 | chirps aigus (discrets) |
| `springHighDelayRatio` / `springHighT60Seconds` / `springHighLevel` | 1/2,3 / 1 s / 0,3 | à l'oreille | brillance de la queue |
| `springModSeconds` / `springModHzA` / `B` | ±50 µs, 0,31 / 0,43 Hz | §9 « modulation infime » | queue tenue : pas de chorus audible |
| `springPreLowHz` / `springPreHighHz` | 100 Hz / 5 kHz | §9 transducteur | réponse de la cuve au bruit rose |
| `springPostLowHz` / `springPostHighHz` | 80 Hz / 4,5 kHz | capteur | idem |
| `springDriveVolts` / `springDriveAmount` | 5 V / 0,7 | §9 « légère saturation » | MIX à fond sur une basse poussée |
| `springWetGain` | 1,4 | mesuré : mouillé au même RMS que le sec (scie 220 Hz) | rendu `16_full_wet_melody` |
| `springShockVolts` / `springShockSeconds` | 12 V / 4 ms | à l'oreille | rendu `15_tank_shock` |
| `outputDcBlockHz` | 5 Hz | sécurité | — |
| `outputClipKnee` | 0,85 | sécurité | ne doit jamais s'entendre en jeu normal |
| `arpMinBpm` / `arpMaxBpm` | 20 / 280 pas/min | manuel (RATE) | — (testé) |
| `arpGateFraction` | 50 % du pas | H20 | rendu `17_arp_up_3oct_sync` |
| `arpAccentAttackSeconds` / `arpAccentReleaseSeconds` / `arpAccentVolts` | 1 ms / 60 ms / 5 V | H21 | rendu `19_acid_seq` |
| `arpGateVolts` / `arpClockOutVolts` | 8 V / 5 V | manuel (sorties gate) | — |
| `arpCvThresholdVolts` | 2,5 V | entrées logiques | — (testé) |
| `arpTapExitSeconds` / `arpTapMaxGapSeconds` | 1 s / 3 s | manuel (TAP) | — (testé) |
| `arpClockInTimeoutSeconds` | 2 s | sécurité (CLOCK IN débranché) | — |
| `gateOutVolts` | 8 V | manuel (GATE OUT) | — |
| `triggerHighVolts` / `triggerLowVolts` | 1,2 V / 0,8 V | manuel (TRIGGER IN > 1,2 V) + hystérésis | — (testé) |
| `envAmtInFullScaleVolts` | 8 V | H24 | +ENV → ENV AMT IN, knob au centre |
| `vcaAmtInFullScaleVolts` | 8 V | manuel (maximum à +8 V), H23 | rendu `26_am_lfo_vca` |
| `kbOutUnipolarOffsetVolts` | 5 V | réglage global KB OUT 0..+10 V, H22 | — |

Valeurs vérifiées par les tests (`ctest`) : justesse 1 V/oct à ±3 cents de do1 à do7, auto-oscillation à ±10 cents
de la coupure (110 Hz, 440 Hz, 1,76 kHz) et suivi 1:1 à ±10 cents par octave, perte de basses à 50 Hz égale à
1/(1+k) à ±1 dB, pente de 24 dB/oct ±1,5 dB, temps ADSR à ±8 %, glide LCR/LCT/EXP à ±2 %.
