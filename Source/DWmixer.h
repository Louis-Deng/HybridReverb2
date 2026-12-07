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

template <typename SignalType>
class DWmixer
{
public:
    void prepare(double sampleRate)
    {
        proportion.reset(sampleRate, ParameterSmoothing::seconds);
    }

    void processBuffer(const float* dryBuffer, float* wetBuffer, int numSamples)
    {
        for (int sample = 0; sample < numSamples; ++sample)
        {
            const auto wetGain = proportion.getNextValue();
            // Above unity, boost the wet signal without adding an inverted dry signal.
            const auto dryGain = juce::jmax(SignalType{}, static_cast<SignalType>(1) - wetGain);
            wetBuffer[sample] = static_cast<float>(dryGain * dryBuffer[sample] + wetGain * wetBuffer[sample]);
        }
    }

    juce::SmoothedValue<SignalType> wetGainSmoother() const noexcept { return proportion; }

    void injectProportion(SignalType input, bool immediate)
    {
        ParameterSmoothing::setTarget(proportion, input, immediate);
    }

private:
    juce::SmoothedValue<SignalType> proportion { 0 };
};
