/*
  ==============================================================================

    ConvolutionManager.h
    Created: 16 Aug 2024 11:54:14am
    Author:  Louis Deng

  ==============================================================================
*/

#pragma once

#include <array>

template <typename SignalType>
class ConvolutionManager
{
public:
    ConvolutionManager()
        : longestIRSeconds(calculateLongestIRSeconds())
    {
    }

    void processBlock(juce::dsp::AudioBlock<SignalType>& block)
    {
        convolution.process(juce::dsp::ProcessContextReplacing<SignalType>(block));
    }

    void prepare(double sampleRate, int maximumBlockSize, int outputChannels)
    {
        convolution.prepare({ sampleRate, static_cast<juce::uint32>(maximumBlockSize),
                             static_cast<juce::uint32>(juce::jmax(1, outputChannels)) });
    }

    void changeIR(int roomIndex)
    {
        const auto& resources = getResources();
        if (roomIndex < 1 || roomIndex > static_cast<int>(resources.size()))
            return;

        const auto& resource = resources[static_cast<size_t>(roomIndex - 1)];
        convolution.loadImpulseResponse(resource.data, resource.size, juce::dsp::Convolution::Stereo::yes,
                                        juce::dsp::Convolution::Trim::no, 0,
                                        juce::dsp::Convolution::Normalise::yes);
    }

    double getLongestIRSeconds() const noexcept { return longestIRSeconds; }

private:
    struct Resource
    {
        const char* data;
        size_t size;
    };

    static const std::array<Resource, 5>& getResources()
    {
        static const std::array<Resource, 5> resources {{
            { BinaryData::aula_wav, BinaryData::aula_wavSize },
            { BinaryData::lecture_wav, BinaryData::lecture_wavSize },
            { BinaryData::meeting_wav, BinaryData::meeting_wavSize },
            { BinaryData::office_wav, BinaryData::office_wavSize },
            { BinaryData::stair_wav, BinaryData::stair_wavSize }
        }};
        return resources;
    }

    static double calculateLongestIRSeconds()
    {
        static const auto seconds = []
        {
            juce::WavAudioFormat wav;
            double longest = 0.0;
            for (const auto& resource : getResources())
            {
                std::unique_ptr<juce::AudioFormatReader> reader(
                    wav.createReaderFor(new juce::MemoryInputStream(resource.data, resource.size, false), true));
                if (reader != nullptr && reader->sampleRate > 0.0)
                    longest = juce::jmax(longest, static_cast<double>(reader->lengthInSamples) / reader->sampleRate);
            }
            return longest;
        }();
        return seconds;
    }

    juce::dsp::Convolution convolution { juce::dsp::Convolution::NonUniform { 256 } };
    const double longestIRSeconds;
};
