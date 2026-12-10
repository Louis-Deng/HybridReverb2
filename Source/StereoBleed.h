#pragma once

#include <JuceHeader.h>
#include "Utility/ParameterSmoothing.h"

class StereoBleed
{
public:
    static constexpr float maxDelayPercent = 33.0f;

    void prepare(double newSampleRate, double longestRT60, float amount, double roomRT60, float delayPercent)
    {
        sampleRate = newSampleRate;
        const auto capacity = delayInSamples(longestRT60, maxDelayPercent) + 1;
        history.setSize(2, capacity);
        gain.reset(sampleRate, ParameterSmoothing::seconds);
        gain.setCurrentAndTargetValue(amount);
        tapBlend.reset(sampleRate, ParameterSmoothing::seconds);
        reset(delayInSamples(roomRT60, delayPercent));
    }

    void releaseResources() noexcept { history = juce::AudioBuffer<float>(); }

    int delayInSamples(double rt60, float percent) const noexcept
    {
        // Express the crossfeed delay as a fraction of the selected room's measured decay time.
        return juce::roundToInt(sampleRate * rt60 * percent / 100.0);
    }

    void reset(int delay) noexcept
    {
        writeIndex = 0;
        availableHistory = 0;
        previousTap = nextTap = delay;
        tapBlend.setCurrentAndTargetValue(1.0f);
    }

    void process(juce::dsp::AudioBlock<float>& wet, float amount, int delay) noexcept
    {
        gain.setTargetValue(amount);
        auto* left = wet.getChannelPointer(0);
        auto* right = wet.getChannelPointer(1);
        auto* leftHistory = history.getWritePointer(0);
        auto* rightHistory = history.getWritePointer(1);
        const int capacity = history.getNumSamples();

        for (size_t i = 0; i < wet.getNumSamples(); ++i)
        {
            // Crossfade between fixed taps so delay automation does not sweep pitch through the history buffer.
            if (!tapBlend.isSmoothing() && delay != nextTap)
            {
                previousTap = nextTap;
                nextTap = delay;
                tapBlend.setCurrentAndTargetValue(0.0f);
                tapBlend.setTargetValue(1.0f);
            }

            // Store both originals before crossfeeding, including for the zero-delay tap.
            leftHistory[writeIndex] = left[i];
            rightHistory[writeIndex] = right[i];
            const float blend = tapBlend.getNextValue();
            const float bleedGain = gain.getNextValue();
            if (bleedGain != 0.0f)
            {
                const auto read = [&](const float* channel, int tap)
                {
                    if (tap > availableHistory)
                        return 0.0f;
                    const auto index = writeIndex - tap;
                    return channel[index < 0 ? index + capacity : index];
                };
                const auto crossfeed = [&](const float* channel)
                {
                    const auto next = read(channel, nextTap);
                    if (blend == 1.0f)
                        return next;
                    const auto previous = read(channel, previousTap);
                    return previous + blend * (next - previous);
                };
                left[i] += bleedGain * crossfeed(rightHistory);
                right[i] += bleedGain * crossfeed(leftHistory);
            }

            if (++writeIndex == capacity)
                writeIndex = 0;
            availableHistory = juce::jmin(availableHistory + 1, capacity - 1);
        }
    }

private:
    juce::AudioBuffer<float> history;
    juce::SmoothedValue<float> gain;
    juce::SmoothedValue<float> tapBlend;
    double sampleRate = 0.0;
    int writeIndex = 0;
    int availableHistory = 0;
    int previousTap = 0;
    int nextTap = 0;
};
