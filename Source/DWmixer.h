/*
  ==============================================================================

    DWmixer.h
    Created: 10 Aug 2024 11:40:58am
    Author:  Louis Deng

    Dry/Wet signal mixer.

  ==============================================================================
*/

#pragma once

#include "Utility/ParameterSmoothing.h"
#include <cstddef>
#include <type_traits>

template <typename SignalType> class DWmixer
{
public:
    void prepare(double sampleRate) { proportion.reset(sampleRate, ParameterSmoothing::seconds); }

    void processBuffer(const float* dryBuffer, float* wetBuffer, int numSamps)
    {
        processBuffer(dryBuffer, wetBuffer, wetBuffer, numSamps);
    }

    template <typename ObserveWetSample>
    void processBuffer(const float* dryBuffer, float* wetBuffer, int numSamps, ObserveWetSample observeWetSample)
    {
        processBuffer(dryBuffer, wetBuffer, wetBuffer, numSamps, observeWetSample);
    }

    // Output may alias either input because both contributions are read before each write.
    template <typename ObserveWetSample = std::nullptr_t>
    void processBuffer(const float* dryBuffer, const float* wetBuffer, float* output, int numSamps,
                       ObserveWetSample observeWetSample = nullptr)
    {
        for (int sample = 0; sample < numSamps; ++sample)
        {
            const auto wetGain = proportion.getNextValue();
            const auto wetSample = wetGain * wetBuffer[sample];
            if constexpr (!std::is_same_v<ObserveWetSample, std::nullptr_t>)
                observeWetSample(wetSample);
            // Above unity, boost the wet signal without adding an inverted dry signal.
            const auto dryGain = juce::jmax(SignalType{}, static_cast<SignalType>(1) - wetGain);
            output[sample] = static_cast<float>(dryGain * dryBuffer[sample] + wetSample);
        }
    }

    juce::SmoothedValue<SignalType> wetGainSmoother() const noexcept { return proportion; }

    void injectProportion(SignalType input, bool immediate)
    {
        ParameterSmoothing::setTarget(proportion, input, immediate);
    }

private:
    juce::SmoothedValue<SignalType> proportion{0};
};
