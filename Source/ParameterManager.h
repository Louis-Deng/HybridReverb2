#pragma once

#include <JuceHeader.h>
#include "ConvolutionManager.h"
#include "LateReverbManager.h"
#include "DWmixer.h"

// Read APVTS atomics and update DSP only on the processing thread or during preparation.
class ParameterManager
{
public:
    static constexpr auto matrixRotationSpeedID = "06-matrix-speed";
    static constexpr float defaultMatrixRotationSpeed = 100.0f;

    static constexpr auto stereoBleedID = "07-stereo-bleed";
    static constexpr auto bleedDelayID = "08-bleed-delay";
    static constexpr float defaultStereoBleed = 35.0f;
    static constexpr float defaultBleedDelay = 3.0f;

    static constexpr auto earlyReflectionsMixID = "09-early-reflections-mix";
    static constexpr auto lateReverbMixID = "10-late-reverb-mix";
    static constexpr float defaultStageMix = 50.0f;

    ParameterManager(juce::AudioProcessorValueTreeState& state,
                     DWmixer<double>& mixerLeft, DWmixer<double>& mixerRight,
                     LateReverbManager<double>& lateLeft, LateReverbManager<double>& lateRight,
                     ConvolutionManager<float>& convolution);

    void applyParametersToDSP(bool force = false);
    double getDecayTime() const noexcept;
    float getEarlyReflectionsMix() const noexcept
    {
        return earlyReflectionsMix->load(std::memory_order_relaxed) / 100.0f;
    }
    float getLateReverbMix() const noexcept
    {
        return lateReverbMix->load(std::memory_order_relaxed) / 100.0f;
    }
    float getStereoBleedGain() const noexcept { return stereoBleed->load(std::memory_order_relaxed) / 100.0f; }
    float getBleedDelayPercent() const noexcept { return bleedDelay->load(std::memory_order_relaxed); }

private:
    DWmixer<double>* const mixers[2];
    LateReverbManager<double>* const lateReverbs[2];
    ConvolutionManager<float>& convolution;

    const std::atomic<float>* const mix;
    const std::atomic<float>* const room;
    const std::atomic<float>* const decay;
    const std::atomic<float>* const modulationAmount;
    const std::atomic<float>* const modulationRate;
    const std::atomic<float>* const damping;
    const std::atomic<float>* const matrixRotationSpeed;
    const std::atomic<float>* const stereoBleed;
    const std::atomic<float>* const bleedDelay;
    const std::atomic<float>* const earlyReflectionsMix;
    const std::atomic<float>* const lateReverbMix;

    struct Values
    {
        float mix;
        int room;
        float decay;
        float modulationAmount;
        float modulationRate;
        float damping;
        float matrixRotationSpeed;
    };

    Values applied {};
};
