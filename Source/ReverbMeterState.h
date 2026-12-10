#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

class ReverbMeterState
{
public:
    static constexpr int dry = 0;
    static constexpr int early = dry + 1;
    static constexpr int combCount = 16;
    static constexpr int firstCombInput = early + 1;
    static constexpr int firstCombOutput = firstCombInput + combCount;
    static constexpr int matrix = firstCombOutput + combCount;
    static constexpr int firstAllPass = matrix + 1;
    static constexpr int allPassCount = 4;
    static constexpr int tapCount = firstAllPass + allPassCount;
    static constexpr int maxChannels = 2;

    struct Channel
    {
        void add(int tap, double sample) noexcept { energy[tap] += sample * sample; }
        std::array<double, tapCount> energy{};
    };

    // The editor only requests metering. The audio callback owns the RMS accumulators.
    void setVisible(bool visible) noexcept
    {
        if (visible)
            viewers.fetch_add(1, std::memory_order_relaxed);
        else
            viewers.fetch_sub(1, std::memory_order_relaxed);
    }

    void prepare(double sampleRate, int channels) noexcept
    {
        window = juce::jmax(1, juce::roundToInt(sampleRate * 0.05));
        activeChannels.store(channels, std::memory_order_relaxed);
        reset();
    }

    void reset() noexcept
    {
        pending = {};
        remaining = window;
        for (auto& channel : published)
            for (auto& tap : channel)
                tap.store(0.0f, std::memory_order_relaxed);
        revision.fetch_add(1, std::memory_order_release);
    }

    bool beginBlock(float earlyTarget, float lateTarget) noexcept
    {
        const bool enabled = viewers.load(std::memory_order_relaxed) > 0;
        if (enabled != wasEnabled)
        {
            reset();
            wasEnabled = enabled;
        }
        if (enabled)
        {
            earlyMuted.store(earlyTarget == 0.0f, std::memory_order_relaxed);
            lateMuted.store(lateTarget == 0.0f, std::memory_order_relaxed);
        }
        return enabled;
    }

    int samplesRemaining() const noexcept { return remaining; }
    Channel& accumulator(int channel) noexcept { return pending[channel]; }

    // Publish mean square over one full window. The editor applies 10 log10 to display power in dBFS.
    void finishChunk(int count, int channels) noexcept
    {
        remaining -= count;
        if (remaining != 0)
            return;

        for (int channel = 0; channel < channels; ++channel)
            for (int tap = 0; tap < tapCount; ++tap)
                published[channel][tap].store(static_cast<float>(pending[channel].energy[tap] / window),
                                              std::memory_order_relaxed);
        pending = {};
        remaining = window;
        revision.fetch_add(1, std::memory_order_release);
    }

    unsigned frameRevision() const noexcept { return revision.load(std::memory_order_acquire); }

    float meanSquare(int channel, int tap) const noexcept
    {
        return published[channel][tap].load(std::memory_order_relaxed);
    }

    int channels() const noexcept { return activeChannels.load(std::memory_order_relaxed); }
    bool isMuted(int tap) const noexcept
    {
        if (tap == dry)
            return false;
        return (tap == early ? earlyMuted : lateMuted).load(std::memory_order_relaxed);
    }

private:
    static_assert(std::atomic<float>::is_always_lock_free);
    std::atomic<int> viewers{0}, activeChannels{2};
    std::atomic<unsigned> revision{0};
    std::atomic<bool> earlyMuted{true}, lateMuted{true};
    std::array<Channel, maxChannels> pending{};
    std::array<std::array<std::atomic<float>, tapCount>, maxChannels> published{};
    int window = 1, remaining = 1;
    bool wasEnabled = false;
};
