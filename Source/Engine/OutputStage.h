#pragma once

#include "DSP/SpringReverb.h"
#include "DSP/Utilities.h"

// Chaîne de sortie commune (§8), à la fréquence de base, après la décimation du ×4 :
//   sortie du VCA ─► [REVERB IN] ─► reverb à ressort ─► REVERB OUT (100 % mouillé)
//        └────────── sec ─────────────────┴─► MIX ─► couplage AC ─► EURORACK OUT ─► VOLUME ─► ±5 V → ±1,
//        écrêtage doux
// MIX : 0 = sec seul, 1 = mouillé seul (fondu linéaire). VOLUME n'agit ni sur REVERB OUT ni sur EURORACK OUT.
namespace gmz
{
struct OutputFrame
{
    float main = 0.0f;        // sortie du plugin, ±1
    float reverbOut = 0.0f;   // REVERB OUT (V)
    float eurorackOut = 0.0f; // EURORACK OUT (V)
};

class OutputStage
{
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    // Valeurs du panneau ; la première après prepare() s'applique sans lissage.
    void setMix(float mix) noexcept;
    void setVolume(float volume) noexcept;
    void shock() noexcept { reverb.shock(); }

    OutputFrame processSample(float vcaVolts) noexcept;

private:
    dsp::SpringReverb reverb;
    dsp::OnePole acCoupling;
    dsp::Smoother mixSmooth, volumeSmooth;
    float mixTarget = 0.15f, volumeTarget = 0.7f;
    bool mixPrimed = false, volumePrimed = false;
};
} // namespace gmz
