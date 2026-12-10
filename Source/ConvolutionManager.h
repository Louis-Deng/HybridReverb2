/*
  ==============================================================================

    ConvolutionManager.h
    Created: 16 Aug 2024 11:54:14am
    Author:  Louis Deng

  ==============================================================================
*/

#pragma once

#include <array>

template <typename SignalType> class ConvolutionManager
{
public:
    ConvolutionManager() : longestIRSeconds(calculateLongestIRSeconds()) {}

    void processBlock(juce::dsp::AudioBlock<SignalType>& block)
    {
        convolutions[activeRoom]->process(juce::dsp::ProcessContextReplacing<SignalType>(block));
    }

    void prepare(double sampleRate, int maximumBlockSize, int outputChannels)
    {
        const juce::dsp::ProcessSpec spec{sampleRate, static_cast<juce::uint32>(maximumBlockSize),
                                          static_cast<juce::uint32>(juce::jmax(1, outputChannels))};
        // Preload all rooms before playback so committing a room change needs no IR loading.
        if (messageQueue == nullptr)
            messageQueue = std::make_unique<juce::dsp::ConvolutionMessageQueue>();

        const auto& resources = getResources();
        for (size_t index = 0; index < resources.size(); ++index)
        {
            auto& convolution = convolutions[index];
            if (convolution == nullptr)
            {
                convolution =
                    std::make_unique<juce::dsp::Convolution>(juce::dsp::Convolution::NonUniform{256}, *messageQueue);
                const auto& resource = resources[index];
                convolution->loadImpulseResponse(resource.data, resource.size, juce::dsp::Convolution::Stereo::yes,
                                                 juce::dsp::Convolution::Trim::no, 0,
                                                 juce::dsp::Convolution::Normalise::yes);
            }
            convolution->prepare(spec);
        }
        activeRoom = requestedRoom;
    }

    void releaseResources() noexcept
    {
        // Each convolution borrows the queue, so destroy the engines first.
        convolutions = {};
        messageQueue.reset();
    }

    void changeIR(int roomIndex)
    {
        if (roomIndex >= 1 && roomIndex <= static_cast<int>(roomCount))
            requestedRoom = static_cast<size_t>(roomIndex - 1);
    }

    bool hasPendingRoomChange() const noexcept { return activeRoom != requestedRoom; }

    // Called at the processor's silent fade midpoint. Reset both engines so stale tails cannot reappear.
    bool applyPendingRoomChange()
    {
        if (!hasPendingRoomChange())
            return false;

        convolutions[activeRoom]->reset();
        activeRoom = requestedRoom;
        convolutions[activeRoom]->reset();
        return true;
    }

    double getLongestIRSeconds() const noexcept { return longestIRSeconds; }

    double getActiveRT60Seconds() const noexcept { return getResources()[activeRoom].rt60Seconds; }

    static double getLongestRT60Seconds() noexcept
    {
        double longest = 0.0;
        for (const auto& resource : getResources())
            longest = juce::jmax(longest, resource.rt60Seconds);
        return longest;
    }

private:
    static constexpr size_t roomCount = 5;

    struct Resource
    {
        const char* data;
        size_t size;
        double rt60Seconds;
    };

    static const std::array<Resource, roomCount>& getResources()
    {
        // RT60 estimates extrapolated from the -5 to -25 dB stereo energy decay.
        static const std::array<Resource, roomCount> resources{
            {{BinaryData::aula_wav, BinaryData::aula_wavSize, 0.530},
             {BinaryData::lecture_wav, BinaryData::lecture_wavSize, 0.301},
             {BinaryData::meeting_wav, BinaryData::meeting_wavSize, 0.094},
             {BinaryData::office_wav, BinaryData::office_wavSize, 0.146},
             {BinaryData::stair_wav, BinaryData::stair_wavSize, 0.199}}};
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

    std::unique_ptr<juce::dsp::ConvolutionMessageQueue> messageQueue;
    std::array<std::unique_ptr<juce::dsp::Convolution>, roomCount> convolutions;
    size_t activeRoom = 0;
    size_t requestedRoom = 0;
    const double longestIRSeconds;
};
