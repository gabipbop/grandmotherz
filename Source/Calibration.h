#pragma once

// Valeurs incertaines, isolées ici pour être calées à l'écoute (§17 de la spec, détail dans
// docs/CALIBRATION.md). Chaque constante cite son hypothèse (Hn) ou sa source. Aucun include JUCE.
namespace gmz::cal
{
// --- Notes et glide -------------------------------------------------------------------------------
inline constexpr float glideMinSeconds = 0.001f;      // GLIDE juste au-dessus de 0
inline constexpr float glideMaxSeconds = 5.0f;        // H1 : GLIDE au maximum
inline constexpr float fineTuneSemitones = 1.0f;      // H13 : course de FINE TUNE (±)
inline constexpr float pitchVarianceMaxCents = 40.0f; // réglage global v1.1.3 : off à ±40 cents

// --- Oscillateurs -----------------------------------------------------------------------------------
inline constexpr float narrowPulseWidth = 0.10f; // H3 : rapport cyclique de l'impulsion étroite
inline constexpr float minPulseWidth = 0.05f;    // §4 : PWM bornée à 5–95 %
inline constexpr float maxPulseWidth = 0.95f;
inline constexpr float osc2RangeSemitones = 7.0f;      // réglage global, défaut ±7 (0..18)
inline constexpr float osc2SyncRangeSemitones = 24.0f; // H4 : FREQUENCY en SYNC = 0 → +24 demi-tons
inline constexpr float linFmIndexPerVolt = 0.2f;  // H5 : LIN FM, Δf/f par volt (linéaire, pas through-zero)
inline constexpr float triangleBulge = 0.06f;     // triangle « un peu bombé » (0 = idéal)
inline constexpr float vcoBandwidthHz = 16000.0f; // coins arrondis (bande passante finie des VCO)
inline constexpr float vcoAcCouplingHz = 6.0f;    // couplage AC des sorties d'onde (tilt du carré)
inline constexpr float driftCents = 2.5f;         // drift analogique, amplitude crête
inline constexpr float driftSeconds = 1.5f;       // drift : temps de lissage des pas aléatoires

// --- Mixeur ------------------------------------------------------------------------------------------
inline constexpr float mixerLinearTravel = 0.6f;       // H11 : un VCO seul reste linéaire jusqu'à 13 h
inline constexpr float mixerSaturationSoftness = 0.8f; // pente de la compression au-delà du coude
inline constexpr float mixerAsymmetry = 0.08f;         // légère asymétrie (harmoniques paires)
inline constexpr float noiseLevelVolts = 3.0f;         // bruit blanc à fond (crête ≈ ±5 V)

// --- Filtre -------------------------------------------------------------------------------------------
inline constexpr float cutoffMinHz = 10.0f; // §6
inline constexpr float cutoffMaxHz = 20000.0f;
inline constexpr float selfOscTravel = 0.88f;   // H12 : début de l'auto-oscillation
inline constexpr float maxFeedback = 5.0f;      // gain de boucle à 100 % de RESONANCE (repris de TORO)
inline constexpr float ladderInputVolts = 5.0f; // tension qui mène la paire d'entrée à tanh(1)
inline constexpr float envAmtOctaves = 8.0f;    // H14 : ENV AMT à fond = +ENV (8 V) en 1 V/oct

// --- Enveloppe ----------------------------------------------------------------------------------------
// Loi des knobs ATTACK / DECAY / RELEASE (H6) : interpolation log-linéaire entre des points mesurés
// (course 0..1 de 7 h à 17 h ; 9 h ≈ 0,7 s, 12 h ≈ 2,2 s, 17 h ≈ 13,3 s, bas de course 2 ms).
inline constexpr float envLawTravel[] = {0.0f, 0.2f, 0.5f, 1.0f};
inline constexpr float envLawSeconds[] = {0.002f, 0.7f, 2.2f, 13.3f};
inline constexpr float envPeakVolts = 8.0f;           // H7 : +ENV OUT 0 → +8 V
inline constexpr float multiTrigFastSeconds = 0.004f; // §3.1 Multi Trig rapide
inline constexpr float multiTrigSlowSeconds = 0.020f; // §3.1 Multi Trig lent

// --- Modulation (LFO, S/H, molettes) ------------------------------------------------------------------
inline constexpr float lfoRateMinHz = 0.07f;         // manuel : RATE de 0,07 Hz…
inline constexpr float lfoRateMaxHz = 1300.0f;       // … à 1,3 kHz
inline constexpr float lfoPeakVolts = 5.0f;          // manuel : WAVE OUT 10 V crête à crête, S/H OUT ±5 V
inline constexpr float lfoSyncThresholdVolts = 1.0f; // §10 : front montant > ~1 V sur SYNC IN
inline constexpr float lfoPitchMaxOctaves = 2.0f;    // H15 : PITCH AMT et MOD à fond = ±2 octaves
inline constexpr float lfoPitchAmtExponent = 2.0f;   // H15 : loi quadratique (vibrato fin en début de course)
inline constexpr float lfoCutoffMaxOctaves = 5.0f;   // H16 : CUTOFF AMT à fond = WAVE OUT (±5 V) en 1 V/oct
inline constexpr float lfoPwMaxSwing = 0.45f;        // H17 : PULSE WIDTH AMT à fond = ±45 % (butées 5–95 %)
inline constexpr float pitchBendDefaultSemitones = 2.0f; // réglage global v1.1.3 : 0 (off) à 12, défaut 2
inline constexpr float wheelSmoothingSeconds = 0.002f;   // lissage des molettes (pas de MIDI → pas audibles)

// --- Utilitaires et sortie ----------------------------------------------------------------------------
inline constexpr float hpfMinHz = 20.0f; // H10
inline constexpr float hpfMaxHz = 5000.0f;
inline constexpr float attenuatorNormalVolts = 8.0f; // §11 : ATTENUATOR IN normalisé à +8 V
inline constexpr float outputDcBlockHz = 5.0f;
inline constexpr float outputVolts = 5.0f;     // ±5 V interne → ±1,0 en sortie
inline constexpr float outputClipKnee = 0.85f; // écrêtage doux de sécurité au-delà de 0,85
inline constexpr float paramSmoothingSeconds = 0.005f;
inline constexpr float kbVelRangeVolts = 10.0f; // KB VEL OUT : −5..+5 V (défaut) ou 0..+10 V (réglage global)
} // namespace gmz::cal
