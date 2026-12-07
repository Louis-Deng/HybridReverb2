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

    ParameterManager(juce::AudioProcessorValueTreeState& state,
                     DWmixer<double>& mixerLeft, DWmixer<double>& mixerRight,
                     LateReverbManager<double>& lateLeft, LateReverbManager<double>& lateRight,
                     ConvolutionManager<float>& convolution);

    void applyParametersToDSP(bool force = false);
    double getDecayTime() const noexcept;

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
