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
    static constexpr auto stereoBleedID = "07-stereo-bleed";
    static constexpr auto bleedDelayID = "08-bleed-delay";
    static constexpr auto earlyReflectionsMixID = "09-early-reflections-mix";
    static constexpr auto lateReverbMixID = "10-late-reverb-mix";

    static constexpr int maxChannels = 6;
    using MixerBank = std::array<DWmixer<double>, maxChannels>;
    using LateBank = std::array<std::unique_ptr<LateReverbManager<double>>, maxChannels>;
    using RoomBank = std::array<std::unique_ptr<ConvolutionManager<float>>, 3>;

    ParameterManager(juce::AudioProcessorValueTreeState&, MixerBank&, LateBank&, RoomBank&);

    void applyParametersToDSP(int channels, bool force = false);
    double getDecayTime() const noexcept;
    float getEarlyReflectionsMix() const noexcept
    {
        return earlyReflectionsMix->load(std::memory_order_relaxed) / 100.0f;
    }
    float getLateReverbMix() const noexcept
    {
        return lateReverbMix->load(std::memory_order_relaxed) / 100.0f;
    }
    float getStereoBleedGain() const noexcept { return stereoBleed->load(std::memory_order_relaxed) / 100.0f; }
    float getBleedDelayPercent() const noexcept { return bleedDelay->load(std::memory_order_relaxed); }

private:
    MixerBank& mixers;
    LateBank& lateReverbs;
    RoomBank& convolutions;

    const std::atomic<float>* const mix;
    const std::atomic<float>* const room;
    const std::atomic<float>* const decay;
    const std::atomic<float>* const modulationAmount;
    const std::atomic<float>* const modulationRate;
    const std::atomic<float>* const damping;
    const std::atomic<float>* const matrixRotationSpeed;
    const std::atomic<float>* const stereoBleed;
    const std::atomic<float>* const bleedDelay;
    const std::atomic<float>* const earlyReflectionsMix;
    const std::atomic<float>* const lateReverbMix;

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
