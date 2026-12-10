#include "Engine/OutputStage.h"

#include "Calibration.h"

#include <algorithm>

namespace gmz
{
void OutputStage::prepare(double sampleRate)
{
    reverb.prepare(sampleRate);
    acCoupling.prepare(sampleRate);
    acCoupling.setCutoff(cal::outputDcBlockHz);
    mixSmooth.prepare(sampleRate);
    volumeSmooth.prepare(sampleRate);
    mixPrimed = volumePrimed = false;
    reset();
}

void OutputStage::reset() noexcept
{
    reverb.reset();
    acCoupling.reset();
    mixSmooth.snap(mixTarget);
    volumeSmooth.snap(volumeTarget);
}

void OutputStage::setMix(float mix) noexcept
{
    mixTarget = std::clamp(mix, 0.0f, 1.0f);
    if (!mixPrimed)
        mixSmooth.snap(mixTarget);
    mixPrimed = true;
}

void OutputStage::setVolume(float volume) noexcept
{
    volumeTarget = std::clamp(volume, 0.0f, 1.0f);
    if (!volumePrimed)
        volumeSmooth.snap(volumeTarget);
    volumePrimed = true;
}

OutputFrame OutputStage::processSample(float vcaVolts) noexcept
{
    OutputFrame f;
    f.reverbOut = reverb.processSample(vcaVolts); // REVERB IN normalisé sur la sortie du VCA
    const float mix = mixSmooth.process(mixTarget);
    const float mixed = vcaVolts * (1.0f - mix) + f.reverbOut * mix;
    f.eurorackOut = acCoupling.highpass(mixed);
    const float vol = volumeSmooth.process(volumeTarget);
    f.main = dsp::softClip(f.eurorackOut * vol / cal::outputVolts, cal::outputClipKnee);
    return f;
}
} // namespace gmz
