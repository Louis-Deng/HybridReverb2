#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ctime>
#include <functional>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;
constexpr float inputPeak = 0.125f;
constexpr float peakLimit = 4.0f; // 32 times the stimulus peak, including wet summing.
struct Knob
{
    const char* testName;
    const char* parameterName;
};

constexpr std::array<Knob, 10> knobCases {{
    { "dry-wet-mix", "Dry/Wet Mix" },
    { "decay-time", "Decay Time t60" },
    { "modulation-amount", "Modulation Amt" },
    { "modulation-rate", "Modulation Rate" },
    { "damping", "Damping" },
    { "matrix-rotation-speed", "Matrix Rotation Speed" },
    { "stereo-bleed", "Stereo Bleed" },
    { "bleed-delay", "Bleed Delay" },
    { "early-reflections-mix", "Early Reflections Mix" },
    { "late-reverb-mix", "Late Reverb Mix" }
}};

struct Layout
{
    int sampleRate;
    int blockSize;
    int inputs;
    int outputs;
};

struct Measurements
{
    double earlyTail = 0.0;
    double lateTail = 0.0;
    double lowBand = 0.0;
    double highBand = 0.0;
    double peak = 0.0;
};

double threadCpuNanoseconds()
{
    timespec now {};
    if (clock_gettime (CLOCK_THREAD_CPUTIME_ID, &now) != 0)
        throw std::runtime_error ("Could not read the thread CPU clock");
    return static_cast<double> (now.tv_sec) * 1e9 + static_cast<double> (now.tv_nsec);
}

void require (bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error (message);
}

class Probe
{
public:
    Probe (juce::AudioPluginInstance& instance, Layout spec) : plugin (instance), layout (spec)
    {
        juce::AudioProcessor::BusesLayout buses;
        buses.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (layout.inputs));
        buses.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (layout.outputs));
        require (plugin.setBusesLayout (buses), "VST3 rejected the requested bus layout");

        for (size_t i = 0; i < knobCases.size(); ++i)
            knobs[i] = &parameter (knobCases[i].parameterName);
    }

    juce::AudioProcessorParameter& parameter (const char* name)
    {
        for (auto* candidate : plugin.getParameters())
            if (candidate->getName (64) == name)
                return *candidate;

        throw std::runtime_error (std::string ("Missing host parameter ") + name);
    }

    void defaults()
    {
        for (auto* knob : knobs)
            knob->setValueNotifyingHost (knob->getDefaultValue());
        parameter ("Menu Item").setValueNotifyingHost (0.0f);
        parameter ("PreFiltering").setValueNotifyingHost (0.0f);
    }

    Measurements render (const std::string& name, double inputSeconds, double tailSeconds,
                         const std::function<void (int, int)>& automate = {}, bool expectDry = false,
                         bool checkDecay = false)
    {
        const int inputBlocks = blocksFor (inputSeconds);
        juce::AudioBuffer<float> block (layout.outputs, layout.blockSize);
        juce::AudioBuffer<float> input (layout.inputs, layout.blockSize);
        juce::MidiBuffer midi;
        juce::Random noise (0x5eed);
        plugin.prepareToPlay (layout.sampleRate, layout.blockSize);
        struct Release
        {
            juce::AudioPluginInstance& plugin;
            ~Release() { plugin.releaseResources(); }
        } release { plugin };

        const double reportedTail = plugin.getTailLengthSeconds();
        const int tailBlocks = blocksFor (checkDecay && std::isfinite (reportedTail)
                                              ? std::max (tailSeconds, reportedTail + 0.5) : tailSeconds);
        // At maximum decay the feedback delays can outlast a short analysis window.
        const int windowBlocks = std::min (tailBlocks / 2, blocksFor (checkDecay ? 2.0 : 0.25));
        std::array<double, 2> low {};
        const double alpha = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 1000.0 / layout.sampleRate);
        std::vector<double> wall, cpu;
        wall.reserve (inputBlocks + tailBlocks);
        cpu.reserve (inputBlocks + tailBlocks);
        Measurements stats;

        for (int n = 0; n < inputBlocks + tailBlocks; ++n)
        {
            if (automate && n < inputBlocks)
                automate (n, inputBlocks);

            block.clear();
            if (n < inputBlocks)
            {
                for (int ch = 0; ch < layout.inputs; ++ch)
                    for (int i = 0; i < layout.blockSize; ++i)
                        input.setSample (ch, i, inputPeak * (2.0f * noise.nextFloat() - 1.0f));

                if (n == 0)
                    input.setSample (0, 0, inputPeak);

                for (int ch = 0; ch < layout.inputs; ++ch)
                    block.copyFrom (ch, 0, input, ch, 0, layout.blockSize);
            }

            const auto cpuStart = threadCpuNanoseconds();
            const auto start = Clock::now();
            plugin.processBlock (block, midi);
            const double elapsed = std::chrono::duration<double, std::nano> (Clock::now() - start).count();
            const double cpuElapsed = threadCpuNanoseconds() - cpuStart;
            // Keep room changes and tail processing in the timing distribution.
            if (n >= blocksFor (0.05))
            {
                wall.push_back (elapsed);
                cpu.push_back (cpuElapsed);
            }

            const int tailBlock = n - inputBlocks;
            for (int ch = 0; ch < layout.outputs; ++ch)
                for (int i = 0; i < layout.blockSize; ++i)
                {
                    const float value = block.getSample (ch, i);
                    if (! std::isfinite (value) || std::abs (value) > peakLimit)
                        throw std::runtime_error (name + ": non-finite or excessive output at block "
                                                  + std::to_string (n));
                    if (expectDry)
                    {
                        const float expected = tailBlock < 0 ? input.getSample (ch, i) : 0.0f;
                        if (std::abs (value - expected) > 1e-6f)
                            throw std::runtime_error (name + ": dry output differs from input");
                    }

                    stats.peak = std::max (stats.peak, static_cast<double> (std::abs (value)));
                    const double energy = static_cast<double> (value) * value;
                    if (tailBlock >= 0 && tailBlock < windowBlocks)
                    {
                        stats.earlyTail += energy;
                        low[ch] += alpha * (value - low[ch]);
                        const double high = value - low[ch];
                        stats.lowBand += low[ch] * low[ch];
                        stats.highBand += high * high;
                    }
                    if (tailBlock >= tailBlocks - windowBlocks)
                        stats.lateTail += energy;
                }
        }

        if (checkDecay)
        {
            std::cout << name << " | tail energy ratio "
                      << 10.0 * std::log10 (stats.lateTail / stats.earlyTail) << " dB\n";
            require (stats.earlyTail > 1e-10 && stats.lateTail < 0.01 * stats.earlyTail,
                     name + ": tail did not decay by 20 dB across the measured windows");
        }

        std::sort (wall.begin(), wall.end());
        std::sort (cpu.begin(), cpu.end());
        const auto p99 = wall[static_cast<size_t> (std::ceil (0.99 * wall.size())) - 1];
        const double deadline = 1e9 * layout.blockSize / layout.sampleRate;
        worstP99 = std::max (worstP99, p99 / deadline);
        std::cout << name << " | peak " << stats.peak << " | median "
                  << cpu[cpu.size() / 2] / layout.blockSize << " CPU ns/sample | p99 "
                  << 100.0 * p99 / deadline << "% of block\n";
        return stats;
    }

    std::array<juce::AudioProcessorParameter*, knobCases.size()> knobs {};
    double worstP99 = 0.0;

private:
    int blocksFor (double seconds) const
    {
        return static_cast<int> (std::ceil (seconds * layout.sampleRate / layout.blockSize));
    }

    juce::AudioPluginInstance& plugin;
    Layout layout;
};

void checkToggleState (juce::AudioPluginInstance& plugin, Probe& test)
{
    auto& toggle = test.parameter ("PreFiltering");
    toggle.setValueNotifyingHost (1.0f);
    juce::MemoryBlock state;
    plugin.getStateInformation (state);
    toggle.setValueNotifyingHost (0.0f);
    plugin.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    require (toggle.getValue() > 0.5f, "PreFiltering toggle did not survive preset recall");

    auto& mix = test.parameter ("Dry/Wet Mix");
    auto& bleed = test.parameter ("Stereo Bleed");
    auto& earlyMix = test.parameter ("Early Reflections Mix");
    auto& lateMix = test.parameter ("Late Reverb Mix");
    mix.setValueNotifyingHost (0.0f);
    bleed.setValueNotifyingHost (1.0f);
    earlyMix.setValueNotifyingHost (0.0f);
    lateMix.setValueNotifyingHost (0.0f);
    toggle.setValueNotifyingHost (0.0f);

    juce::XmlElement legacyState ("PVT");
    auto* savedToggle = legacyState.createNewChildElement ("PARAM");
    savedToggle->setAttribute ("id", "01-prefilt");
    savedToggle->setAttribute ("value", 1);
    juce::MemoryBlock componentState;
    juce::AudioProcessor::copyXmlToBinary (legacyState, componentState);

    juce::XmlElement vstState ("VST3PluginState");
    vstState.createNewChildElement ("IComponent")->addTextElement (componentState.toBase64Encoding());
    juce::AudioProcessor::copyXmlToBinary (vstState, state);
    plugin.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    require (toggle.getValue() > 0.5f, "An explicit value was lost in partial state recall");
    require (std::abs (mix.getValue() - mix.getDefaultValue()) < 1e-5f,
             "Missing dry/wet mix retained the previous instance value");
    require (std::abs (bleed.getValue()) < 1e-5f, "Legacy state did not disable stereo bleed");
    for (auto* stageMix : { &earlyMix, &lateMix })
        require (std::abs (stageMix->getCurrentValueAsText().getFloatValue() - 100.0f) < 0.1f,
                 "Legacy state did not restore the full stage mix");
}

void stressSettings (Probe& test)
{
    test.defaults();
    for (const auto index : { 1, 2, 3, 5, 6, 7 })
        test.knobs[static_cast<size_t> (index)]->setValueNotifyingHost (1.0f);
}

void checkKnob (Probe& test, size_t index, bool checkWetResponse)
{
    auto& knob = *test.knobs[index];
    std::array<Measurements, 2> endpoints;
    for (int endpoint = 0; endpoint < 2; ++endpoint)
    {
        test.defaults();
        if (index == 3)
            test.knobs[2]->setValueNotifyingHost (1.0f);
        if (index == 4)
            test.knobs[1]->setValueNotifyingHost (1.0f);
        knob.setValueNotifyingHost (static_cast<float> (endpoint));
        endpoints[endpoint] = test.render (std::string (knobCases[index].parameterName) + (endpoint ? " max" : " min"),
                                           index == 3 ? 1.1 : 0.4, 1.0, {},
                                           checkWetResponse && index == 0 && endpoint == 0);
    }

    if (checkWetResponse && index == 0)
        require (endpoints[1].earlyTail > 1e-8, "Full wet mix produced no measurable tail");
    if (checkWetResponse && index == 1)
        require (endpoints[1].lateTail > 4.0 * endpoints[0].lateTail,
                 "Maximum decay did not retain more late energy");
    if (checkWetResponse && index == 4)
        require (endpoints[1].highBand * endpoints[0].lowBand < endpoints[0].highBand * endpoints[1].lowBand,
                 "Maximum damping did not reduce the high-to-low energy ratio");

    stressSettings (test);
    test.render (std::string (knobCases[index].parameterName) + " automation", 0.65, 0.35,
                 [&](int block, int count)
                 {
                     const auto sweep = static_cast<float> (block) / (count / 2);
                     knob.setValueNotifyingHost (block < count / 2 ? sweep
                                                                  : static_cast<float> (block % 2));
                 });
}

void checkStageMix (juce::AudioPluginInstance& plugin, Probe& test, const char* name, bool checkLateStage)
{
    constexpr int rate = 48000;
    constexpr int blockSize = 512;
    constexpr int length = blockSize * 48;
    auto& mix = test.parameter (name);
    auto& otherMix = test.parameter (checkLateStage ? "Early Reflections Mix" : "Late Reverb Mix");
    require (std::abs (mix.getDefaultValue() - mix.getValueForText ("100")) < 1e-5f,
             std::string (name) + " does not default to 100%");

    const auto render = [&](float position)
    {
        test.defaults();
        test.parameter ("Dry/Wet Mix").setValueNotifyingHost (1.0f);
        otherMix.setValueNotifyingHost (checkLateStage ? 0.0f : otherMix.getValueForText ("100"));
        mix.setValueNotifyingHost (position);
        plugin.prepareToPlay (rate, blockSize);
        juce::AudioBuffer<float> result (2, length);
        result.clear();
        result.setSample (0, 0, 0.125f);

        juce::MidiBuffer midi;
        for (int offset = 0; offset < length; offset += blockSize)
        {
            juce::AudioBuffer<float> block (result.getArrayOfWritePointers(), 2, offset, blockSize);
            plugin.processBlock (block, midi);
        }

        plugin.releaseResources();
        return result;
    };

    const auto dry = render (0.0f);
    if (checkLateStage)
        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < length; ++sample)
            {
                const float input = channel == 0 && sample == 0 ? 0.125f : 0.0f;
                if (dry.getSample (channel, sample) != input)
                    throw std::runtime_error ("0% Late Reverb Mix did not preserve its input");
            }

    const auto half = render (0.5f);
    const auto unity = render (mix.getValueForText ("100"));
    const auto boosted = render (1.0f);
    require (dry.getMagnitude (0, 0, length) > 1e-5f && unity.getMagnitude (0, 0, length) > 1e-5f,
             "The dry bypass and convolved path must both produce a response");

    for (int channel = 0; channel < 2; ++channel)
        for (int sample = 0; sample < length; ++sample)
        {
            const auto drySample = dry.getSample (channel, sample);
            const auto wetSample = unity.getSample (channel, sample);
            if (! (std::abs (half.getSample (channel, sample) - 0.5f * (drySample + wetSample)) < 1e-6f))
                throw std::runtime_error (std::string (name) + " at 50% did not blend the dry and wet paths equally");
            if (! (std::abs (boosted.getSample (channel, sample) - 1.5f * wetSample) < 1e-6f))
                throw std::runtime_error (std::string (name) + " at 150% did not boost the wet path by 1.5x");
        }
}

void checkSurroundRouting (juce::AudioPluginInstance& plugin, Probe& test)
{
    constexpr int channels = 6;
    constexpr int lfe = 3;
    constexpr int blockSize = 512;
    constexpr int length = 64 * blockSize;
    constexpr float impulse = 0.125f;
    test.defaults();
    auto& mix = test.parameter ("Dry/Wet Mix");
    mix.setValueNotifyingHost (mix.getValueForText ("100"));
    test.parameter ("Stereo Bleed").setValueNotifyingHost (0.0f);

    const auto render = [&](bool lfeOnly)
    {
        juce::AudioBuffer<float> audio (channels, length);
        audio.clear();
        for (int channel = 0; channel < channels; ++channel)
            if (!lfeOnly || channel == lfe)
                audio.setSample (channel, channel, impulse);

        plugin.prepareToPlay (48000.0, blockSize);
        juce::MidiBuffer midi;
        for (int offset = 0; offset < length; offset += blockSize)
        {
            juce::AudioBuffer<float> block (audio.getArrayOfWritePointers(), channels, offset, blockSize);
            plugin.processBlock (block, midi);
        }
        plugin.releaseResources();
        return audio;
    };

    const auto isolated = render (true);
    const auto full = render (false);
    for (int sample = 0; sample < length; ++sample)
    {
        const float expected = sample == lfe ? impulse : 0.0f;
        require (isolated.getSample (lfe, sample) == expected && full.getSample (lfe, sample) == expected,
                 "The LFE channel must pass through unchanged");
    }
    for (int channel = 0; channel < channels; ++channel)
    {
        if (channel == lfe)
            continue;
        require (isolated.getMagnitude (channel, 0, length) < 1.0e-7f, "LFE leaked into another channel");
        require (full.getMagnitude (channel, blockSize, length - blockSize) > 1.0e-6f,
                 "Missing reverb tail on 5.1 channel " + std::to_string (channel));
    }
}

void checkRoomTail (Probe& test)
{
    stressSettings (test);
    auto& lateMix = test.parameter ("Late Reverb Mix");
    lateMix.setValueNotifyingHost (lateMix.getValueForText ("100"));
    auto& room = test.parameter ("Menu Item");
    test.render ("Maximum decay, room switching and silent tail", 1.0, 22.0,
                 [&](int block, int count)
                 {
                     const auto roomIndex = std::min (4, 5 * block / count);
                     room.setValueNotifyingHost (static_cast<float> (roomIndex) / 4.0f);
                     test.knobs[4]->setValueNotifyingHost (static_cast<float> (roomIndex % 2));
                 }, false, true);
}
}

int runVst3DspCheck (const char* pluginPath, const juce::String& name, double p99Budget)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI initialise;
        juce::AudioPluginFormatManager formats;
        auto vst3 = std::make_unique<juce::VST3PluginFormat>();
        juce::OwnedArray<juce::PluginDescription> descriptions;
        vst3->findAllTypesForFile (descriptions, pluginPath);
        require (descriptions.size() == 1, "Expected one VST3 plugin");
        formats.addFormat (std::move (vst3));

        std::cout << std::fixed << std::setprecision (2);
        const auto run = [&](Layout spec, const auto& check)
        {
            std::cout << "\n" << name << " | " << spec.sampleRate << " Hz, " << spec.blockSize << " samples, "
                      << spec.inputs << " in / " << spec.outputs << " out\n";
            juce::String error;
            auto plugin = formats.createPluginInstance (*descriptions[0], spec.sampleRate, spec.blockSize, error);
            require (plugin != nullptr, "Could not load VST3: " + error.toStdString());
            Probe test (*plugin, spec);
            check (*plugin, test);
            if (test.worstP99 > 0.0)
            {
                const auto percent = 100.0 * test.worstP99;
                std::cout << "Worst scenario p99: " << percent << "% of block\n";
                if (p99Budget > 0.0)
                    require (percent <= p99Budget, "CPU budget exceeded");
            }
        };

        constexpr Layout stereoSmall { 48000, 64, 2, 2 };
        constexpr Layout stereoLarge { 48000, 512, 2, 2 };
        const auto knob = std::find_if (knobCases.begin(), knobCases.end(),
                                       [&](const Knob& entry) { return name == entry.testName; });
        if (knob != knobCases.end())
        {
            const auto index = static_cast<size_t> (knob - knobCases.begin());
            run (stereoSmall, [&](auto&, Probe& test) { checkKnob (test, index, false); });
            run (stereoLarge, [&](auto& plugin, Probe& test)
            {
                checkKnob (test, index, true);
                if (name == "early-reflections-mix")
                    checkStageMix (plugin, test, "Early Reflections Mix", false);
                if (name == "late-reverb-mix")
                    checkStageMix (plugin, test, "Late Reverb Mix", true);
            });
        }
        else if (name == "defaults")
        {
            const auto checkDefaults = [](auto&, Probe& test)
            {
                test.defaults();
                test.render ("All defaults", 0.4, 0.3);
            };
            run (stereoSmall, checkDefaults);
            run (stereoLarge, checkDefaults);
        }
        else if (name == "prefilter-state")
        {
            run (stereoLarge, checkToggleState);
        }
        else if (name == "surround-routing")
        {
            run ({ 48000, 512, 6, 6 }, checkSurroundRouting);
        }
        else
        {
            const auto checkTail = [](auto&, Probe& test) { checkRoomTail (test); };
            if (name == "room-tail-stereo")
                run (stereoLarge, checkTail);
            else if (name == "room-tail-mono")
                run ({ 44100, 512, 1, 1 }, checkTail);
            else if (name == "room-tail-mono-to-stereo")
                run ({ 96000, 512, 1, 2 }, checkTail);
            else
                throw std::runtime_error ("Unknown DSP check: " + name.toStdString());
        }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "DSP check failed: " << error.what() << '\n';
        return 1;
    }
}
