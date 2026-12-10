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
    static constexpr size_t roomCount = 5;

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
        convolutions = {};
        messageQueue.reset();
    }

    void changeIR(int roomIndex)
    {
        if (roomIndex >= 1 && roomIndex <= static_cast<int>(roomCount))
            requestedRoom = static_cast<size_t>(roomIndex - 1);
    }

    bool hasPendingRoomChange() const noexcept { return activeRoom != requestedRoom; }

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

    double getActiveRT60Seconds() const noexcept { return getRoomRT60Seconds(activeRoom); }

    static const char* getRoomName(size_t index) noexcept { return getResources()[index].name; }

    static double getRoomRT60Seconds(size_t index) noexcept { return getResources()[index].rt60Seconds; }

    static double getLongestRT60Seconds() noexcept
    {
        double longest = 0.0;
        for (const auto& resource : getResources())
            longest = juce::jmax(longest, resource.rt60Seconds);
        return longest;
    }

private:
    struct Resource
    {
        const char* name;
        const char* data;
        size_t size;
        double rt60Seconds;
    };

    static const std::array<Resource, roomCount>& getResources()
    {
        // RT60 measurements of the original binaural room impulse responses.
        static const std::array<Resource, roomCount> resources{
            {{"Aula Carolina", BinaryData::aula_wav, BinaryData::aula_wavSize, 7.08},
             {"Lecture", BinaryData::lecture_wav, BinaryData::lecture_wavSize, 1.29},
             {"Meeting", BinaryData::meeting_wav, BinaryData::meeting_wavSize, 0.63},
             {"Office", BinaryData::office_wav, BinaryData::office_wavSize, 0.65},
             {"Stairway", BinaryData::stair_wav, BinaryData::stair_wavSize, 1.95}}};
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
