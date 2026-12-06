/*
  ==============================================================================

    DWmixer.h
    Created: 10 Aug 2024 11:40:58am
    Author:  Louis Deng
 
    Dry/Wet signal mixer.

  ==============================================================================
*/

#pragma once

template <typename SignalType>
class DWmixer
{
public:
    void processBuffer(const float* dryBuffer, float* wetBuffer, int numSamples) const
    {
        const auto dryGain = static_cast<SignalType>(1.0) - proportion;
        for (int sample = 0; sample < numSamples; ++sample)
            wetBuffer[sample] = static_cast<float>(dryGain * dryBuffer[sample] + proportion * wetBuffer[sample]);
    }

    void injectProportion(SignalType input) { proportion = input; }

private:
    SignalType proportion = 0;
};
