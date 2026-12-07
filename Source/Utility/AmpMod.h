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
#include "ParameterSmoothing.h"


class AmplitudeModulationCurve
{
public:
    AmplitudeModulationCurve()
    {
        std::mt19937 generator(std::random_device{}());
        phaseOffset = std::uniform_real_distribution<float>(0.0f, twoPi)(generator);
    }

    void setAmount(float samples, bool immediate)
    {
        ParameterSmoothing::setTarget(amount, samples, immediate);
    }

    void setRate(float hertz, bool immediate)
    {
        ParameterSmoothing::setTarget(rate, hertz, immediate);
    }

    void setSR(float sampleRate)
    {
        fs = sampleRate;
        phase = 0.0;
        amount.reset(sampleRate, ParameterSmoothing::seconds);
        rate.reset(sampleRate, ParameterSmoothing::seconds);
    }

    float tick()
    {
        phase += static_cast<double>(rate.getNextValue()) / fs;
        phase -= std::floor(phase);
        return amount.getNextValue() * static_cast<float>(std::sin(twoPi * phase + phaseOffset));
    }

private:
    static constexpr float twoPi = juce::MathConstants<float>::twoPi;
    float fs = 48000.0f;
    double phase = 0.0;
    float phaseOffset = 0.0f;
    juce::SmoothedValue<float> amount { 0.0f };
    juce::SmoothedValue<float> rate { 0.0f };
};
