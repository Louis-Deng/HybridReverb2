#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <numeric>

class SignalMeterState
{
public:
    enum class Port
    {
        input,
        output
    };
    static constexpr int maxChannels = 6;

    struct Reading
    {
        std::array<float, maxChannels> peak{}, meanSquare{};
        float momentaryPower = 0.0f;
        int channels = 0;
        unsigned revision = 0;
    };

    struct Readings
    {
        Reading input, output;
    };

    void setLayout(int inputs, int outputs) noexcept
    {
        const auto inputCount = juce::jlimit(0, maxChannels, inputs);
        const auto outputCount = juce::jlimit(0, maxChannels, outputs);
        layout.store(inputCount + layoutRadix * outputCount, std::memory_order_relaxed);
    }

    void prepare(double sampleRate, int inputs, int outputs)
    {
        window = juce::jmax(1, juce::roundToInt(sampleRate * 0.05));
        const auto shelf = makeShelf(sampleRate);
        const auto highPass = makeHighPass(sampleRate);
        input.prepare(inputs, shelf, highPass, window);
        output.prepare(outputs, shelf, highPass, window);
        setLayout(inputs, outputs);
    }

    void reset() noexcept
    {
        input.reset(window);
        output.reset(window);
    }

    void setVisible(bool visible) noexcept { viewers.fetch_add(visible ? 1 : -1, std::memory_order_relaxed); }

    bool beginBlock() noexcept
    {
        const bool enabled = viewers.load(std::memory_order_relaxed) > 0;
        if (enabled != wasEnabled)
        {
            reset();
            wasEnabled = enabled;
        }
        return enabled;
    }

    void measure(Port port, const juce::AudioBuffer<float>& buffer) noexcept
    {
        (port == Port::input ? input : output).measure(buffer, window);
    }

    Readings read() const noexcept
    {
        const auto counts = layout.load(std::memory_order_relaxed);
        return {input.read(counts % layoutRadix), output.read(counts / layoutRadix)};
    }

private:
    using Coefficients = juce::dsp::IIR::Coefficients<double>;
    using Filter = juce::dsp::IIR::Filter<double>;

    // ITU-R BS.1770 K weighting, with the two biquads recalculated at the host sample rate.
    static Coefficients::Ptr makeShelf(double sampleRate)
    {
        const auto k = std::tan(juce::MathConstants<double>::pi * 1681.974450955533 / sampleRate);
        const auto k2 = k * k;
        const auto damping = k / 0.7071752369554196;
        const auto highGain = std::pow(10.0, 3.999843853973347 / 20.0);
        const auto midGain = std::pow(highGain, 0.4996667741545416);
        return new Coefficients(highGain + midGain * damping + k2, 2.0 * (k2 - highGain),
                                highGain - midGain * damping + k2, 1.0 + damping + k2, 2.0 * (k2 - 1.0),
                                1.0 - damping + k2);
    }

    static Coefficients::Ptr makeHighPass(double sampleRate)
    {
        const auto k = std::tan(juce::MathConstants<double>::pi * 38.13547087602444 / sampleRate);
        const auto k2 = k * k;
        const auto damping = k / 0.5003270373238773;
        const auto denominator = 1.0 + damping + k2;
        return new Coefficients(1.0, -2.0, 1.0, 1.0, 2.0 * (k2 - 1.0) / denominator,
                                (1.0 - damping + k2) / denominator);
    }

    struct Bus
    {
        void prepare(int count, const Coefficients::Ptr& shelf, const Coefficients::Ptr& highPass, int window)
        {
            channels.store(juce::jlimit(0, maxChannels, count), std::memory_order_relaxed);
            for (auto& channel : filters)
            {
                channel[0].coefficients = shelf;
                channel[1].coefficients = highPass;
            }
            reset(window);
        }

        void reset(int window) noexcept
        {
            for (auto& channel : filters)
                for (auto& filter : channel)
                    filter.reset();
            remaining = window;
            pendingPeak = {};
            heldPeak = {};
            peakHoldWindows = {};
            pendingEnergy = {};
            weightedEnergy = 0.0;
            loudnessWindows.fill(0.0);
            historyIndex = filled = 0;
            for (int channel = 0; channel < maxChannels; ++channel)
            {
                peak[channel].store(0.0f, std::memory_order_relaxed);
                meanSquare[channel].store(0.0f, std::memory_order_relaxed);
            }
            momentaryPower.store(0.0f, std::memory_order_relaxed);
            revision.fetch_add(1, std::memory_order_release);
        }

        void measure(const juce::AudioBuffer<float>& buffer, int window) noexcept
        {
            const auto channelCount = channels.load(std::memory_order_relaxed);
            for (int offset = 0; offset < buffer.getNumSamples();)
            {
                const auto count = juce::jmin(remaining, buffer.getNumSamples() - offset);
                for (int channel = 0; channel < channelCount; ++channel)
                {
                    const auto* samples = buffer.getReadPointer(channel, offset);
                    auto& filter = filters[channel];
                    const auto weight = channelCount < 6 || channel < 3 ? 1.0 : channel == 3 ? 0.0 : 1.41;
                    for (int i = 0; i < count; ++i)
                    {
                        const auto sample = std::isfinite(samples[i]) ? samples[i] : 0.0f;
                        pendingPeak[channel] = juce::jmax(pendingPeak[channel], std::abs(sample));
                        pendingEnergy[channel] += static_cast<double>(sample) * sample;
                        if (weight > 0.0)
                        {
                            const auto weighted = filter[1].processSample(filter[0].processSample(sample));
                            weightedEnergy += weight * weighted * weighted;
                        }
                    }
                }
                remaining -= count;
                offset += count;
                if (remaining == 0)
                    publish(window);
            }
        }

        Reading read(int channelCount) const noexcept
        {
            Reading result;
            result.revision = revision.load(std::memory_order_acquire);
            result.channels = channelCount;
            if (channels.load(std::memory_order_relaxed) != channelCount)
                return result;
            for (int channel = 0; channel < maxChannels; ++channel)
            {
                result.peak[channel] = peak[channel].load(std::memory_order_relaxed);
                result.meanSquare[channel] = meanSquare[channel].load(std::memory_order_relaxed);
            }
            result.momentaryPower = momentaryPower.load(std::memory_order_relaxed);
            return result;
        }

        void publish(int window) noexcept
        {
            for (int channel = 0; channel < maxChannels; ++channel)
            {
                // Hold transients on the audio side so a slow UI poll cannot miss them.
                if (pendingPeak[channel] >= heldPeak[channel])
                {
                    heldPeak[channel] = pendingPeak[channel];
                    peakHoldWindows[channel] = 3;
                }
                else if (peakHoldWindows[channel] > 0)
                    --peakHoldWindows[channel];
                else
                    heldPeak[channel] = juce::jmax(pendingPeak[channel], heldPeak[channel] * 0.871f);
                peak[channel].store(heldPeak[channel], std::memory_order_relaxed);
                meanSquare[channel].store(static_cast<float>(pendingEnergy[channel] / window),
                                          std::memory_order_relaxed);
            }
            // Momentary loudness sums the weighted channels over eight 50 ms windows.
            loudnessWindows[historyIndex] = weightedEnergy;
            historyIndex = (historyIndex + 1) % loudnessWindows.size();
            filled = juce::jmin(filled + 1, loudnessWindows.size());
            if (filled == loudnessWindows.size())
                momentaryPower.store(
                    static_cast<float>(std::accumulate(loudnessWindows.begin(), loudnessWindows.end(), 0.0) /
                                       (window * loudnessWindows.size())),
                    std::memory_order_relaxed);
            pendingPeak = {};
            pendingEnergy = {};
            weightedEnergy = 0.0;
            remaining = window;
            revision.fetch_add(1, std::memory_order_release);
        }

        std::array<std::array<Filter, 2>, maxChannels> filters;
        std::array<float, maxChannels> pendingPeak{}, heldPeak{};
        std::array<int, maxChannels> peakHoldWindows{};
        std::array<double, maxChannels> pendingEnergy{};
        std::array<double, 8> loudnessWindows{};
        double weightedEnergy = 0.0;
        size_t historyIndex = 0, filled = 0;
        int remaining = 1;
        std::array<std::atomic<float>, maxChannels> peak{}, meanSquare{};
        std::atomic<float> momentaryPower{0.0f};
        std::atomic<int> channels{0};
        std::atomic<unsigned> revision{0};
    };

    static_assert(std::atomic<float>::is_always_lock_free);
    // Publish the pair together, independently of the channels prepared for audio processing.
    static constexpr int layoutRadix = maxChannels + 1;
    Bus input, output;
    std::atomic<int> layout{0};
    std::atomic<int> viewers{0};
    int window = 1;
    bool wasEnabled = false;
};
