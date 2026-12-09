#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <array>
#include <cmath>
#include <fstream>
#include <iostream>

namespace
{
constexpr int sampleRate = 48000;
constexpr int blockSize = 256;
constexpr int frameRate = 20;
constexpr int duration = 5;
constexpr int samplesPerFrame = sampleRate / frameRate;
constexpr float meterFloor = -84.0f;
constexpr int meterHeight = 108;
constexpr unsigned long panelBackground = 0x141b25;

class CapturePanel final : public juce::Component
{
public:
    explicit CapturePanel (std::unique_ptr<juce::AudioProcessorEditor> pluginEditor)
        : editor (std::move (pluginEditor))
    {
        setOpaque (true);
        addAndMakeVisible (*editor);
        setSize (juce::jmax (440, editor->getWidth()), editor->getHeight() + meterHeight);
    }

    void closeEditor()
    {
        // Detach the VST3 child window while its X11 parent still exists.
        editor.reset();
    }

    void resized() override
    {
        if (editor != nullptr)
            editor->setTopLeftPosition ((getWidth() - editor->getWidth()) / 2, 0);
    }

    void setFrame (int frame, const std::array<float, 2>& peaks)
    {
        elapsed = static_cast<double> (frame) / frameRate;
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto peak = juce::Decibels::gainToDecibels (peaks[channel], meterFloor);
            levels[channel] = juce::jmax (peak, levels[channel] - 24.0f / frameRate);
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff000000u | static_cast<juce::uint32> (panelBackground)));
        const auto top = getHeight() - meterHeight;
        const auto width = getWidth();
        g.setColour (juce::Colours::white);
        g.setFont (16.0f);
        g.drawText ("STEREO OUTPUT", 16, top + 8, 200, 22, juce::Justification::centredLeft);
        g.drawText (juce::String (elapsed, 2) + " s   |   Impulse at 1.00 s",
                    230, top + 8, width - 246, 22, juce::Justification::centredRight);

        for (int channel = 0; channel < 2; ++channel)
        {
            const auto y = top + 35 + channel * 25;
            const auto level = levels[channel];
            const auto fraction = juce::jlimit (0.0f, 1.0f, (level - meterFloor) / -meterFloor);
            const auto barWidth = width - 142;
            g.setColour (juce::Colours::white);
            g.drawText (channel == 0 ? "L" : "R", 16, y, 24, 18, juce::Justification::centredLeft);
            g.setColour (juce::Colour (0xff344252));
            g.fillRoundedRectangle (42.0f, static_cast<float> (y + 2), static_cast<float> (barWidth), 14.0f, 4.0f);
            g.setColour (juce::Colour (0xff61e6ab));
            if (fraction > 0.0f)
                g.fillRoundedRectangle (42.0f, static_cast<float> (y + 2), barWidth * fraction, 14.0f, 4.0f);
            g.setColour (juce::Colours::white);
            const auto label = level <= meterFloor ? juce::String ("-inf") : juce::String (level, 1);
            g.drawText (label + " dBFS", width - 92, y, 76, 18, juce::Justification::centredRight);
        }
    }

private:
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    double elapsed = 0.0;
    std::array<float, 2> levels { meterFloor, meterFloor };
};

bool writeFrame (Display* display, juce::Rectangle<int> bounds, std::vector<char>& pixels,
                 std::ofstream& video)
{
    auto destroyImage = [] (XImage* image) { XDestroyImage (image); };
    std::unique_ptr<XImage, decltype (destroyImage)> image (
        XGetImage (display, DefaultRootWindow (display), bounds.getX(), bounds.getY(),
                   static_cast<unsigned int> (bounds.getWidth()), static_cast<unsigned int> (bounds.getHeight()),
                   AllPlanes, ZPixmap),
        destroyImage);

    if (image == nullptr || image->red_mask != 0xff0000
        || image->green_mask != 0x00ff00 || image->blue_mask != 0x0000ff)
        return false;

    // The desktop peers paint asynchronously. Wait for both the panel and the plugin editor.
    if ((XGetPixel (image.get(), 0, image->height - 1) & 0xffffff) != panelBackground)
        return false;

    bool editorPainted = false;
    for (int y = 8; y < image->height - meterHeight && ! editorPainted; y += 32)
        for (int x = 8; x < image->width && ! editorPainted; x += 32)
            editorPainted = (XGetPixel (image.get(), x, y) & 0xffffff) != 0;
    if (! editorPainted)
        return false;

    auto* destination = pixels.data();
    for (int y = 0; y < image->height; ++y)
        for (int x = 0; x < image->width; ++x)
        {
            const auto pixel = XGetPixel (image.get(), x, y);
            *destination++ = static_cast<char> ((pixel >> 16) & 0xff);
            *destination++ = static_cast<char> ((pixel >> 8) & 0xff);
            *destination++ = static_cast<char> (pixel & 0xff);
        }

    return static_cast<bool> (video.write (pixels.data(), static_cast<std::streamsize> (pixels.size())));
}

juce::AudioProcessorParameter* findParameter (juce::AudioPluginInstance& instance, const char* name)
{
    for (auto* parameter : instance.getParameters())
        if (parameter->getName (64) == name)
            return parameter;
    return nullptr;
}

bool waitForMeterLanes (Display* display, juce::Rectangle<int> bounds, int inputs, int outputs)
{
    // Sample across both idle meter banks, below the axis labels for +3 and 0 dB.
    constexpr int bankWidth = 43;
    constexpr int axisWidth = 28;
    const auto left = bounds.getRight() - 137;
    const auto split = bankWidth + axisWidth;
    const auto destroyImage = [] (XImage* image) { XDestroyImage (image); };
    for (int attempt = 0; attempt < 20; ++attempt)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        std::unique_ptr<XImage, decltype (destroyImage)> row (
            XGetImage (display, DefaultRootWindow (display), left, bounds.getY() + 150,
                       split + bankWidth, 1, AllPlanes, ZPixmap), destroyImage);
        if (row == nullptr)
            continue;

        const auto count = [&](int start)
        {
            int lanes = 0;
            bool withinLane = false;
            for (int x = start; x < start + bankWidth; ++x)
            {
                const bool track = (XGetPixel (row.get(), x, 0) & 0xffffff) == 0x343e3f;
                if (track && !withinLane)
                    ++lanes;
                withinLane = track;
            }
            return lanes;
        };
        if (count (0) == inputs && count (split) == outputs)
            return true;
    }
    return false;
}

bool verifyRoomSelector (Display* display, juce::Rectangle<int> bounds, juce::AudioPluginInstance& plugin)
{
    constexpr int rooms = 5;
    constexpr int rowHeight = 19;
    auto* room = findParameter (plugin, "Menu Item");
    if (room == nullptr)
        return false;

    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;
    const auto destroyImage = [] (XImage* image) { XDestroyImage (image); };
    const auto check = [&](int selected)
    {
        room->setValueNotifyingHost (static_cast<float> (selected) / (rooms - 1));
        audio.clear();
        plugin.processBlock (audio, midi);

        for (int attempt = 0; attempt < 10; ++attempt)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
            std::unique_ptr<XImage, decltype (destroyImage)> image (
                XGetImage (display, DefaultRootWindow (display), bounds.getX() + 43, bounds.getY() + 118,
                           13, rooms * rowHeight, AllPlanes, ZPixmap), destroyImage);
            if (image == nullptr)
                continue;

            bool matches = true;
            for (int row = 0; row < rooms; ++row)
            {
                const auto y = rowHeight * row;
                const auto dot = XGetPixel (image.get(), 0, y) & 0xffffff;
                const auto barGreen = (XGetPixel (image.get(), 12, y) >> 8) & 0xff;
                matches = matches && (dot == 0x63d4bc) == (row == selected) && barGreen > 65;
            }
            if (matches)
                return true;
        }
        return false;
    };

    for (int selected = 0; selected < rooms; ++selected)
        if (!check (selected))
            return false;
    return check (0);
}

// Render the same wet impulse with and without bleed and verify the added signal
// sample by sample across VST3 block boundaries.
juce::String verifyStereoBleed (juce::AudioPluginFormatManager& formats,
                                const juce::PluginDescription& description,
                                const juce::AudioProcessor::BusesLayout& stereo)
{
    constexpr std::array<double, 5> roomRT60 { 7.08, 1.29, 0.63, 0.65, 1.95 };
    struct Scenario
    {
        int rate;
        float amount;
        float delayPercent;
        float delayPosition;
        bool switchRoom;
    };
    constexpr Scenario scenarios[] {
        { 44100, 35.0f, 3.0f, 0.5f, false },
        { 48000, 50.0f, 33.0f, 1.0f, true },
        { 48000, 35.0f, 0.0f, 0.0f, false }
    };
    for (const auto& [rate, amount, delayPercent, delayPosition, switchRoom] : scenarios)
    {
        juce::String error;
        auto instance = formats.createPluginInstance (description, rate, blockSize, error);
        if (instance == nullptr || ! instance->setBusesLayout (stereo))
            return "Could not initialize the stereo bleed test plugin: " + error;

        // Reuse the instance so the all-pass modulators keep their random phase offsets.
        const auto render = [&](size_t room, int channel, int length, float bleedPercent, bool checkState)
        {
            auto* bleed = findParameter (*instance, "Stereo Bleed");
            auto* bleedDelay = findParameter (*instance, "Bleed Delay");
            auto* roomParameter = findParameter (*instance, "Menu Item");
            auto* lateMix = findParameter (*instance, "Late Reverb Mix");
            auto* dryWet = findParameter (*instance, "Dry/Wet Mix");
            auto* modulation = findParameter (*instance, "Modulation Amt");
            if (bleed == nullptr || bleedDelay == nullptr || roomParameter == nullptr || modulation == nullptr || lateMix == nullptr
                || dryWet == nullptr
                || std::abs (bleed->getDefaultValue() - 0.7f) > 1e-5f
                || std::abs (bleedDelay->getDefaultValue() - 0.5f) > 1e-5f)
                return juce::AudioBuffer<float> {};

            bleed->setValueNotifyingHost (bleedPercent / 50.0f);
            bleedDelay->setValueNotifyingHost (delayPosition);
            const auto initialRoom = switchRoom ? (room + 1) % roomRT60.size() : room;
            roomParameter->setValueNotifyingHost (static_cast<float> (initialRoom) / 4.0f);
            modulation->setValueNotifyingHost (0.0f);
            lateMix->setValueNotifyingHost (lateMix->getValueForText ("100"));
            dryWet->setValueNotifyingHost (1.0f);

            if (checkState)
            {
                juce::MemoryBlock state;
                instance->getStateInformation (state);
                bleed->setValueNotifyingHost (0.0f);
                bleedDelay->setValueNotifyingHost (0.0f);
                instance->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
                if (std::abs (bleed->getValue() - bleedPercent / 50.0f) > 1e-5f
                    || std::abs (bleedDelay->getValue() - delayPosition) > 1e-5f)
                    return juce::AudioBuffer<float> {};
            }

            instance->prepareToPlay (rate, blockSize);
            juce::MidiBuffer midi;
            if (switchRoom)
            {
                roomParameter->setValueNotifyingHost (static_cast<float> (room) / 4.0f);
                juce::AudioBuffer<float> silence (2, blockSize);
                for (int block = 0; block < 5; ++block)
                {
                    silence.clear();
                    instance->processBlock (silence, midi);
                }
            }

            juce::AudioBuffer<float> result (2, length);
            result.clear();
            result.setSample (channel, 0, 0.5f);
            for (int offset = 0; offset < length; offset += blockSize)
            {
                juce::AudioBuffer<float> block (result.getArrayOfWritePointers(), 2, offset,
                                               juce::jmin (blockSize, length - offset));
                instance->processBlock (block, midi);
            }
            instance->releaseResources();
            return result;
        };

        for (size_t room = 0; room < roomRT60.size(); ++room)
        {
            const int source = static_cast<int> (room % 2);
            const int tap = juce::roundToInt (rate * roomRT60[room] * delayPercent / 100.0);
            const int length = tap + rate / 2;
            const auto withoutBleed = render (room, source, length, 0.0f, false);
            const auto withBleed = render (room, source, length, amount, true);
            if (withoutBleed.getNumSamples() != length || withBleed.getNumSamples() != length)
                return "Failed to initialize or recall the stereo bleed parameters";

            if (withoutBleed.getMagnitude (source, 0, length - tap) < 1e-5f)
                return "The stereo bleed test impulse produced no usable output";

            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < length; ++sample)
                {
                    const auto added = sample < tap ? 0.0f
                        : amount / 100.0f * withoutBleed.getSample (1 - channel, sample - tap);
                    const auto expected = withoutBleed.getSample (channel, sample) + added;
                    if (! (std::abs (withBleed.getSample (channel, sample) - expected) < 1e-6f))
                        return "Unexpected stereo bleed for room " + juce::String (static_cast<int> (room + 1))
                            + " at " + juce::String (rate) + " Hz, sample " + juce::String (sample);
                }
        }
    }
    return {};
}

int fail (const juce::String& message)
{
    std::cerr << message << '\n';
    return 1;
}
}

int runVst3DspCheck (const char* pluginPath, const juce::String& name, double p99Budget);

int main (int argc, char** argv)
{
    if (argc >= 3 && juce::String (argv[2]) == "--dsp-check")
    {
        if (argc != 4 && argc != 5)
            return fail ("Usage: vst3_ui_capture <plugin.vst3> --dsp-check <name> [p99-budget-percent]");
        const auto budget = argc == 5 ? juce::String (argv[4]).getDoubleValue() : 0.0;
        if (argc == 5 && (! std::isfinite (budget) || budget <= 0.0))
            return fail ("The p99 budget must be a positive percentage");
        return runVst3DspCheck (argv[1], argv[3], budget);
    }

    if (argc != 3)
        return fail ("Usage: vst3_ui_capture <plugin.vst3> <capture-directory> or --dsp-check <name> [p99-budget-percent]");

    std::unique_ptr<Display, decltype (&XCloseDisplay)> display (XOpenDisplay (nullptr), XCloseDisplay);
    if (display == nullptr)
        return fail ("Could not open the capture display");

    juce::ScopedJuceInitialiser_GUI initialiseGui;
    juce::AudioPluginFormatManager formats;
    auto vst3 = std::make_unique<juce::VST3PluginFormat>();
    juce::OwnedArray<juce::PluginDescription> descriptions;
    vst3->findAllTypesForFile (descriptions, argv[1]);
    if (descriptions.size() != 1)
        return fail ("Expected one plugin in the VST3 bundle");
    formats.addFormat (std::move (vst3));

    juce::String error;
    auto plugin = formats.createPluginInstance (*descriptions[0], sampleRate, blockSize, error);
    if (plugin == nullptr)
        return fail ("Could not load VST3: " + error);

    juce::AudioProcessor::BusesLayout stereo;
    stereo.inputBuses.add (juce::AudioChannelSet::stereo());
    stereo.outputBuses.add (juce::AudioChannelSet::stereo());
    if (! plugin->setBusesLayout (stereo))
        return fail ("The plugin did not accept stereo input and output");
    if (const auto result = verifyStereoBleed (formats, *descriptions[0], stereo); result.isNotEmpty())
        return fail (result);

    auto* earlyMix = findParameter (*plugin, "Early Reflections Mix");
    if (earlyMix == nullptr)
        return fail ("Could not find the Early Reflections Mix parameter");
    earlyMix->setValueNotifyingHost (earlyMix->getValueForText ("100"));
    plugin->prepareToPlay (sampleRate, blockSize);
    if (std::abs (earlyMix->getText (earlyMix->getValue(), 64).getFloatValue() - 100.0f) > 1e-5f)
        return fail ("Could not set Early Reflections Mix to 100% for the UI capture");

    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin->createEditorAndMakeActive());
    if (editor == nullptr)
        return fail ("The plugin did not create an editor");

    CapturePanel panel (std::move (editor));
    panel.setTopLeftPosition (20, 20);
    panel.addToDesktop (0);
    panel.setVisible (true);
    const auto bounds = panel.getScreenBounds();

    juce::AudioProcessor::BusesLayout surround;
    surround.inputBuses.add (juce::AudioChannelSet::create5point1());
    surround.outputBuses.add (juce::AudioChannelSet::create5point1());
    auto monoToStereo = stereo;
    monoToStereo.inputBuses.set (0, juce::AudioChannelSet::mono());
    auto* vstClient = plugin->getVST3Client();
    const Steinberg::FUnknownPtr<Steinberg::Vst::IAudioProcessor> vstProcessor (
        vstClient != nullptr ? vstClient->getIComponentPtr() : nullptr);
    if (vstProcessor.get() == nullptr)
        return fail ("Could not access the VST3 bus arrangement interface");

    using namespace Steinberg::Vst::SpeakerArr;
    const auto changeLayout = [&](const auto& layout, Steinberg::Vst::SpeakerArrangement input,
                                 Steinberg::Vst::SpeakerArrangement output)
    {
        const auto inputs = layout.getMainInputChannelSet().size();
        const auto outputs = layout.getMainOutputChannelSet().size();
        plugin->releaseResources();
        // The JUCE host commits its arrangement during prepareToPlay. Deliver it to the VST3
        // component now to exercise a host that negotiates the layout while playback is stopped.
        if (!plugin->setBusesLayout (layout)
            || vstProcessor->setBusArrangements (&input, 1, &output, 1) != Steinberg::kResultOk
            || !waitForMeterLanes (display.get(), bounds, inputs, outputs))
            return false;
        plugin->prepareToPlay (sampleRate, blockSize);
        return waitForMeterLanes (display.get(), bounds, inputs, outputs);
    };
    if (!waitForMeterLanes (display.get(), bounds, 2, 2)
        || !changeLayout (surround, k51, k51)
        || !changeLayout (monoToStereo, kMono, kStereo)
        || !changeLayout (stereo, kStereo, kStereo))
        return fail ("The open editor did not show the host's input and output channel counts");
    if (!verifyRoomSelector (display.get(), bounds, *plugin)
        || !changeLayout (stereo, kStereo, kStereo))
        return fail ("The five room selectors and RT60 bars did not follow the host's room parameter");

    const juce::File output (argv[2]);
    std::unique_ptr<juce::OutputStream> audioStream = output.getChildFile ("audio.wav").createOutputStream();
    juce::WavAudioFormat wav;
    auto audio = wav.createWriterFor (audioStream, juce::AudioFormatWriterOptions()
        .withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24));
    std::ofstream video (output.getChildFile ("frames.rgb").getFullPathName().toStdString(), std::ios::binary);
    std::ofstream metadata (output.getChildFile ("video.txt").getFullPathName().toStdString());
    if (audio == nullptr || ! video || ! metadata)
        return fail ("Could not create the capture files");
    metadata << bounds.getWidth() << 'x' << bounds.getHeight() << ' ' << frameRate << '\n';

    std::vector<char> pixels (static_cast<size_t> (bounds.getWidth() * bounds.getHeight() * 3));
    juce::AudioBuffer<float> storage (2, blockSize);
    juce::MidiBuffer midi;
    int sampleOffset = 0;
    std::array<bool, 2> heardOutput {};
    std::vector<char> idlePixels;
    bool visualizationResponded = false;
    for (int frame = 0; frame < duration * frameRate; ++frame)
    {
        std::array<float, 2> peaks {};
        for (int remaining = samplesPerFrame; remaining > 0;)
        {
            const auto count = juce::jmin (remaining, blockSize);
            juce::AudioBuffer<float> block (storage.getArrayOfWritePointers(), 2, count);
            block.clear();
            if (const auto impulse = sampleRate - sampleOffset; impulse >= 0 && impulse < count)
                for (int channel = 0; channel < 2; ++channel)
                    block.setSample (channel, impulse, 1.0f);

            midi.clear();
            plugin->processBlock (block, midi);
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < count; ++sample)
                {
                    const auto value = block.getSample (channel, sample);
                    if (! std::isfinite (value))
                        return fail ("Non-finite plugin audio output");
                    peaks[channel] = juce::jmax (peaks[channel], std::abs (value));
                }
            if (! audio->writeFromAudioSampleBuffer (block, 0, count))
                return fail ("Could not write the plugin audio");
            sampleOffset += count;
            remaining -= count;
        }

        for (int channel = 0; channel < 2; ++channel)
            heardOutput[channel] = heardOutput[channel] || (frame >= frameRate && peaks[channel] > 1.0e-6f);
        panel.setFrame (frame, peaks);
        const auto attempts = frame == 0 ? 20 : 1;
        bool captured = false;
        for (int attempt = 0; attempt < attempts && ! captured; ++attempt)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1000 / frameRate);
            captured = writeFrame (display.get(), bounds, pixels, video);
        }
        if (! captured)
            return fail ("Could not capture the plugin editor and meters");

        if (frame == 0)
            idlePixels = pixels;
        if (frame >= frameRate && ! visualizationResponded)
        {
            // Capture only the drawable region inside the editor's visualization panel.
            const auto panelTop = bounds.getHeight() - meterHeight - 285;
            for (int y = panelTop + 56; y < panelTop + 258 && ! visualizationResponded; y += 4)
                for (int x = 25; x < bounds.getWidth() - 154 && ! visualizationResponded; x += 4)
                {
                    const auto index = static_cast<size_t> (3 * (y * bounds.getWidth() + x) + 1);
                    const auto lit = static_cast<unsigned char> (pixels[index]);
                    const auto idle = static_cast<unsigned char> (idlePixels[index]);
                    visualizationResponded = lit > idle + 12;
                }
        }
    }

    audio.reset();
    panel.closeEditor();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    panel.removeFromDesktop();
    plugin->releaseResources();
    if (! visualizationResponded)
        return fail ("The RMS visualization did not respond to the impulse");
    return heardOutput[0] && heardOutput[1] ? 0 : fail ("The impulse produced no detectable stereo output");
}
