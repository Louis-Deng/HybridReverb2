/*
  ==============================================================================

    AmpMod.h
    Created: 31 Jul 2024 11:27:28am
    Author:  Louis Deng

  ==============================================================================
*/

#pragma once

#include <cmath>
#include <random>


class AmplitudeModulationCurve
{
public:
    AmplitudeModulationCurve()
    {
        std::mt19937 generator(std::random_device{}());
        phaseOffset = std::uniform_real_distribution<float>(0.0f, twoPi)(generator);
    }

    float lModAmpAdd_ = 0.0f; // Delay modulation in samples.
    float lModSpd_ = 0.0f;    // Modulation rate in Hz.

    void setSR(float sampleRate)
    {
        fs = sampleRate;
        phase = 0.0;
    }

    float tick()
    {
        phase += static_cast<double>(lModSpd_) / fs;
        phase -= std::floor(phase);
        return lModAmpAdd_ * static_cast<float>(std::sin(twoPi * phase + phaseOffset));
    }

private:
    static constexpr float twoPi = juce::MathConstants<float>::twoPi;
    float fs = 48000.0f;
    double phase = 0.0;
    float phaseOffset = 0.0f;
};
