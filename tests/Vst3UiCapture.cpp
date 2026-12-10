#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <thread>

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

class TailPlayback final : private juce::Thread
{
public:
    explicit TailPlayback(juce::AudioPluginInstance& instance) : Thread("Editor lifecycle playback"), plugin(instance)
    {
        startThread();
    }

    ~TailPlayback() override { stopThread(-1); }

    std::atomic<int> audibleBlocks{0};
    std::atomic<int> silentBlocks{0};
    std::atomic<bool> finite{true};

private:
    void run() override
    {
        juce::AudioBuffer<float> block(2, blockSize);
        juce::MidiBuffer midi;
        int sample = 0;
        auto deadline = std::chrono::steady_clock::now();
        const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(static_cast<double>(blockSize) / sampleRate));

        while (!threadShouldExit())
        {
            block.clear();
            // Excite the reverberator once, then check its tail through editor transitions.
            if (sample == 0)
                for (int channel = 0; channel < 2; ++channel)
                    block.setSample(channel, 0, 1.0f);
            plugin.processBlock(block, midi);
            bool audible = false;
            for (int channel = 0; channel < 2; ++channel)
                for (int index = 0; index < blockSize; ++index)
                {
                    const auto value = block.getSample(channel, index);
                    if (!std::isfinite(value))
                        finite.store(false);
                    audible |= std::abs(value) > 1.0e-7f;
                }
            if (audible)
                ++audibleBlocks;
            else
                ++silentBlocks;
            sample += blockSize;
            deadline += period;
            std::this_thread::sleep_until(deadline);
        }
    }

    juce::AudioPluginInstance& plugin;
};

class CapturePanel final : public juce::Component
{
public:
    explicit CapturePanel(std::unique_ptr<juce::AudioProcessorEditor> pluginEditor)
    {
        setOpaque(true);
        openEditor(std::move(pluginEditor));
    }

    void openEditor(std::unique_ptr<juce::AudioProcessorEditor> pluginEditor)
    {
        editor = std::move(pluginEditor);
        addAndMakeVisible(*editor);
        setSize(juce::jmax(440, editor->getWidth()), editor->getHeight() + meterHeight);
    }

    void closeEditor()
    {
        // Detach the VST3 child window while its X11 parent still exists.
        editor.reset();
    }

    void resized() override
    {
        if (editor != nullptr)
            editor->setTopLeftPosition((getWidth() - editor->getWidth()) / 2, 0);
    }

    void setFrame(int frame, const std::array<float, 2>& peaks)
    {
        elapsed = static_cast<double>(frame) / frameRate;
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto peak = juce::Decibels::gainToDecibels(peaks[channel], meterFloor);
            levels[channel] = juce::jmax(peak, levels[channel] - 24.0f / frameRate);
        }
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff000000u | static_cast<juce::uint32>(panelBackground)));
        const auto top = getHeight() - meterHeight;
        const auto width = getWidth();
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawText("STEREO OUTPUT", 16, top + 8, 200, 22, juce::Justification::centredLeft);
        g.drawText(juce::String(elapsed, 2) + " s   |   Impulse at 1.00 s", 230, top + 8, width - 246, 22,
                   juce::Justification::centredRight);

        for (int channel = 0; channel < 2; ++channel)
        {
            const auto y = top + 35 + channel * 25;
            const auto level = levels[channel];
            const auto fraction = juce::jlimit(0.0f, 1.0f, (level - meterFloor) / -meterFloor);
            const auto barWidth = width - 142;
            g.setColour(juce::Colours::white);
            g.drawText(channel == 0 ? "L" : "R", 16, y, 24, 18, juce::Justification::centredLeft);
            g.setColour(juce::Colour(0xff344252));
            g.fillRoundedRectangle(42.0f, static_cast<float>(y + 2), static_cast<float>(barWidth), 14.0f, 4.0f);
            g.setColour(juce::Colour(0xff61e6ab));
            if (fraction > 0.0f)
                g.fillRoundedRectangle(42.0f, static_cast<float>(y + 2), barWidth * fraction, 14.0f, 4.0f);
            g.setColour(juce::Colours::white);
            const auto label = level <= meterFloor ? juce::String("-inf") : juce::String(level, 1);
            g.drawText(label + " dBFS", width - 92, y, 76, 18, juce::Justification::centredRight);
        }
    }

private:
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    double elapsed = 0.0;
    std::array<float, 2> levels{meterFloor, meterFloor};
};

juce::String verifyEditorLifecycle(juce::AudioPluginInstance& plugin, CapturePanel& panel)
{
    TailPlayback audio(plugin);
    const auto tailContinues = [&]
    {
        const auto before = audio.audibleBlocks.load();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        return audio.finite.load() && audio.audibleBlocks.load() > before;
    };

    if (!tailContinues())
        return "No audible reverb tail with the editor open";

    const auto initialSilentBlocks = audio.silentBlocks.load();
    for (int cycle = 0; cycle < 2; ++cycle)
    {
        panel.setVisible(false);
        if (!tailContinues())
            return "Reverb tail stopped after hiding the editor";

        panel.closeEditor();
        if (plugin.getActiveEditor() != nullptr || !tailContinues())
            return "Editor did not close cleanly during playback";

        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin.createEditorAndMakeActive());
        if (editor == nullptr)
            return "Could not reopen the editor during playback";
        panel.openEditor(std::move(editor));
        panel.setVisible(true);
        if (!tailContinues())
            return "Reverb tail stopped after reopening the editor";
    }
    return audio.silentBlocks.load() == initialSilentBlocks
               ? juce::String()
               : "Playback produced a silent block during the editor lifecycle";
}

bool writeFrame(Display* display, juce::Rectangle<int> bounds, std::vector<char>& pixels, std::ofstream& video)
{
    auto destroyImage = [](XImage* image) { XDestroyImage(image); };
    std::unique_ptr<XImage, decltype(destroyImage)> image(
        XGetImage(display, DefaultRootWindow(display), bounds.getX(), bounds.getY(),
                  static_cast<unsigned int>(bounds.getWidth()), static_cast<unsigned int>(bounds.getHeight()),
                  AllPlanes, ZPixmap),
        destroyImage);

    if (image == nullptr || image->red_mask != 0xff0000 || image->green_mask != 0x00ff00 ||
        image->blue_mask != 0x0000ff)
        return false;

    // The desktop peers paint asynchronously. Wait for both the panel and the plugin editor.
    if ((XGetPixel(image.get(), 0, image->height - 1) & 0xffffff) != panelBackground)
        return false;

    bool editorPainted = false;
    for (int y = 8; y < image->height - meterHeight && !editorPainted; y += 32)
        for (int x = 8; x < image->width && !editorPainted; x += 32)
            editorPainted = (XGetPixel(image.get(), x, y) & 0xffffff) != 0;
    if (!editorPainted)
        return false;

    auto* destination = pixels.data();
    for (int y = 0; y < image->height; ++y)
        for (int x = 0; x < image->width; ++x)
        {
            const auto pixel = XGetPixel(image.get(), x, y);
            *destination++ = static_cast<char>((pixel >> 16) & 0xff);
            *destination++ = static_cast<char>((pixel >> 8) & 0xff);
            *destination++ = static_cast<char>(pixel & 0xff);
        }

    return static_cast<bool>(video.write(pixels.data(), static_cast<std::streamsize>(pixels.size())));
}

// Render the same wet impulse with and without bleed and verify the added signal
// sample by sample across VST3 block boundaries.
juce::String verifyStereoBleed(juce::AudioPluginFormatManager& formats, const juce::PluginDescription& description,
                               const juce::AudioProcessor::BusesLayout& stereo)
{
    constexpr std::array<double, 5> roomRT60{0.530, 0.301, 0.094, 0.146, 0.199};
    struct Scenario
    {
        int rate;
        float amount;
        float delayPercent;
        float delayPosition;
        bool switchRoom;
    };
    constexpr Scenario scenarios[]{
        {44100, 35.0f, 3.0f, 0.5f, false}, {48000, 50.0f, 33.0f, 1.0f, true}, {48000, 35.0f, 0.0f, 0.0f, false}};
    for (const auto& [rate, amount, delayPercent, delayPosition, switchRoom] : scenarios)
    {
        const int length = rate / 2;
        juce::String error;
        auto instance = formats.createPluginInstance(description, rate, blockSize, error);
        if (instance == nullptr || !instance->setBusesLayout(stereo))
            return "Could not initialize the stereo bleed test plugin: " + error;

        // Reuse the instance so the all-pass modulators keep their random phase offsets.
        const auto render = [&](size_t room, int channel, float bleedPercent, bool checkState)
        {
            const auto find = [&](const char* name)
            {
                for (auto* parameter : instance->getParameters())
                    if (parameter->getName(64) == name)
                        return parameter;
                return static_cast<juce::AudioProcessorParameter*>(nullptr);
            };
            auto* bleed = find("Stereo Bleed");
            auto* bleedDelay = find("Bleed Delay");
            auto* roomParameter = find("Menu Item");
            auto* lateMix = find("Late Reverb Mix");
            auto* dryWet = find("Dry/Wet Mix");
            auto* modulation = find("Modulation Amt");
            if (bleed == nullptr || bleedDelay == nullptr || roomParameter == nullptr || modulation == nullptr ||
                lateMix == nullptr || dryWet == nullptr || std::abs(bleed->getDefaultValue() - 0.7f) > 1e-5f ||
                std::abs(bleedDelay->getDefaultValue() - 0.5f) > 1e-5f)
                return juce::AudioBuffer<float>{};

            bleed->setValueNotifyingHost(bleedPercent / 50.0f);
            bleedDelay->setValueNotifyingHost(delayPosition);
            const auto initialRoom = switchRoom ? (room + 1) % roomRT60.size() : room;
            roomParameter->setValueNotifyingHost(static_cast<float>(initialRoom) / 4.0f);
            modulation->setValueNotifyingHost(0.0f);
            lateMix->setValueNotifyingHost(lateMix->getValueForText("100"));
            dryWet->setValueNotifyingHost(1.0f);

            if (checkState)
            {
                juce::MemoryBlock state;
                instance->getStateInformation(state);
                bleed->setValueNotifyingHost(0.0f);
                bleedDelay->setValueNotifyingHost(0.0f);
                instance->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
                if (std::abs(bleed->getValue() - bleedPercent / 50.0f) > 1e-5f ||
                    std::abs(bleedDelay->getValue() - delayPosition) > 1e-5f)
                    return juce::AudioBuffer<float>{};
            }

            instance->prepareToPlay(rate, blockSize);
            juce::MidiBuffer midi;
            if (switchRoom)
            {
                roomParameter->setValueNotifyingHost(static_cast<float>(room) / 4.0f);
                juce::AudioBuffer<float> silence(2, blockSize);
                for (int block = 0; block < 5; ++block)
                {
                    silence.clear();
                    instance->processBlock(silence, midi);
                }
            }

            juce::AudioBuffer<float> result(2, length);
            result.clear();
            result.setSample(channel, 0, 0.5f);
            for (int offset = 0; offset < length; offset += blockSize)
            {
                juce::AudioBuffer<float> block(result.getArrayOfWritePointers(), 2, offset,
                                               juce::jmin(blockSize, length - offset));
                instance->processBlock(block, midi);
            }
            instance->releaseResources();
            return result;
        };

        for (size_t room = 0; room < roomRT60.size(); ++room)
        {
            const int source = static_cast<int>(room % 2);
            const auto withoutBleed = render(room, source, 0.0f, false);
            const auto withBleed = render(room, source, amount, true);
            if (withoutBleed.getNumSamples() != length || withBleed.getNumSamples() != length)
                return "Failed to initialize or recall the stereo bleed parameters";

            const int tap = juce::roundToInt(rate * roomRT60[room] * delayPercent / 100.0);
            if (withoutBleed.getMagnitude(source, 0, length - tap) < 1e-5f)
                return "The stereo bleed test impulse produced no usable output";

            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < length; ++sample)
                {
                    const auto added =
                        sample < tap ? 0.0f : amount / 100.0f * withoutBleed.getSample(1 - channel, sample - tap);
                    const auto expected = withoutBleed.getSample(channel, sample) + added;
                    if (!(std::abs(withBleed.getSample(channel, sample) - expected) < 1e-6f))
                        return "Unexpected stereo bleed for room " + juce::String(static_cast<int>(room + 1)) + " at " +
                               juce::String(rate) + " Hz, sample " + juce::String(sample);
                }
        }
    }
    return {};
}

int fail(const juce::String& message)
{
    std::cerr << message << '\n';
    return 1;
}
} // namespace

int runVst3DspCheck(const char* pluginPath, const juce::String& name, double p99Budget);

int main(int argc, char** argv)
{
    if (argc >= 3 && juce::String(argv[2]) == "--dsp-check")
    {
        if (argc != 4 && argc != 5)
            return fail("Usage: vst3_ui_capture <plugin.vst3> --dsp-check <name> [p99-budget-percent]");
        const auto budget = argc == 5 ? juce::String(argv[4]).getDoubleValue() : 0.0;
        if (argc == 5 && (!std::isfinite(budget) || budget <= 0.0))
            return fail("The p99 budget must be a positive percentage");
        return runVst3DspCheck(argv[1], argv[3], budget);
    }

    if (argc != 3)
        return fail(
            "Usage: vst3_ui_capture <plugin.vst3> <capture-directory> or --dsp-check <name> [p99-budget-percent]");

    std::unique_ptr<Display, decltype(&XCloseDisplay)> display(XOpenDisplay(nullptr), XCloseDisplay);
    if (display == nullptr)
        return fail("Could not open the capture display");

    juce::ScopedJuceInitialiser_GUI initialiseGui;
    juce::AudioPluginFormatManager formats;
    auto vst3 = std::make_unique<juce::VST3PluginFormat>();
    juce::OwnedArray<juce::PluginDescription> descriptions;
    vst3->findAllTypesForFile(descriptions, argv[1]);
    if (descriptions.size() != 1)
        return fail("Expected one plugin in the VST3 bundle");
    formats.addFormat(std::move(vst3));

    juce::String error;
    auto plugin = formats.createPluginInstance(*descriptions[0], sampleRate, blockSize, error);
    if (plugin == nullptr)
        return fail("Could not load VST3: " + error);

    juce::AudioProcessor::BusesLayout stereo;
    stereo.inputBuses.add(juce::AudioChannelSet::stereo());
    stereo.outputBuses.add(juce::AudioChannelSet::stereo());
    if (!plugin->setBusesLayout(stereo))
        return fail("The plugin did not accept stereo input and output");
    if (const auto result = verifyStereoBleed(formats, *descriptions[0], stereo); result.isNotEmpty())
        return fail(result);
    plugin->prepareToPlay(sampleRate, blockSize);

    std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorAndMakeActive());
    if (editor == nullptr)
        return fail("The plugin did not create an editor");

    CapturePanel panel(std::move(editor));
    panel.setTopLeftPosition(20, 20);
    panel.addToDesktop(0);
    panel.setVisible(true);
    if (const auto result = verifyEditorLifecycle(*plugin, panel); result.isNotEmpty())
        return fail(result);
    // Start the video with an empty tail after the independent lifecycle check.
    plugin->releaseResources();
    plugin->prepareToPlay(sampleRate, blockSize);
    const auto bounds = panel.getScreenBounds();

    const juce::File output(argv[2]);
    std::unique_ptr<juce::OutputStream> audioStream = output.getChildFile("audio.wav").createOutputStream();
    juce::WavAudioFormat wav;
    auto audio = wav.createWriterFor(
        audioStream,
        juce::AudioFormatWriterOptions().withSampleRate(sampleRate).withNumChannels(2).withBitsPerSample(24));
    std::ofstream video(output.getChildFile("frames.rgb").getFullPathName().toStdString(), std::ios::binary);
    std::ofstream metadata(output.getChildFile("video.txt").getFullPathName().toStdString());
    if (audio == nullptr || !video || !metadata)
        return fail("Could not create the capture files");
    metadata << bounds.getWidth() << 'x' << bounds.getHeight() << ' ' << frameRate << '\n';

    std::vector<char> pixels(static_cast<size_t>(bounds.getWidth() * bounds.getHeight() * 3));
    juce::AudioBuffer<float> storage(2, blockSize);
    juce::MidiBuffer midi;
    int sampleOffset = 0;
    std::array<bool, 2> heardOutput{};
    std::vector<char> idlePixels;
    bool visualizationResponded = false;
    for (int frame = 0; frame < duration * frameRate; ++frame)
    {
        std::array<float, 2> peaks{};
        for (int remaining = samplesPerFrame; remaining > 0;)
        {
            const auto count = juce::jmin(remaining, blockSize);
            juce::AudioBuffer<float> block(storage.getArrayOfWritePointers(), 2, count);
            block.clear();
            if (const auto impulse = sampleRate - sampleOffset; impulse >= 0 && impulse < count)
                for (int channel = 0; channel < 2; ++channel)
                    block.setSample(channel, impulse, 1.0f);

            midi.clear();
            plugin->processBlock(block, midi);
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < count; ++sample)
                {
                    const auto value = block.getSample(channel, sample);
                    if (!std::isfinite(value))
                        return fail("Non-finite plugin audio output");
                    peaks[channel] = juce::jmax(peaks[channel], std::abs(value));
                }
            if (!audio->writeFromAudioSampleBuffer(block, 0, count))
                return fail("Could not write the plugin audio");
            sampleOffset += count;
            remaining -= count;
        }

        for (int channel = 0; channel < 2; ++channel)
            heardOutput[channel] = heardOutput[channel] || (frame >= frameRate && peaks[channel] > 1.0e-6f);
        panel.setFrame(frame, peaks);
        const auto attempts = frame == 0 ? 20 : 1;
        bool captured = false;
        for (int attempt = 0; attempt < attempts && !captured; ++attempt)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil(1000 / frameRate);
            captured = writeFrame(display.get(), bounds, pixels, video);
        }
        if (!captured)
            return fail("Could not capture the plugin editor and meters");

        if (frame == 0)
            idlePixels = pixels;
        if (frame >= frameRate && !visualizationResponded)
        {
            // Capture only the drawable region inside the editor's visualization panel.
            const auto panelTop = bounds.getHeight() - meterHeight - 285;
            for (int y = panelTop + 56; y < panelTop + 258 && !visualizationResponded; y += 4)
                for (int x = 25; x < bounds.getWidth() - 25 && !visualizationResponded; x += 4)
                {
                    const auto index = static_cast<size_t>(3 * (y * bounds.getWidth() + x) + 1);
                    const auto lit = static_cast<unsigned char>(pixels[index]);
                    const auto idle = static_cast<unsigned char>(idlePixels[index]);
                    visualizationResponded = lit > idle + 12;
                }
        }
    }

    audio.reset();
    panel.closeEditor();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
    panel.removeFromDesktop();
    plugin->releaseResources();
    if (!visualizationResponded)
        return fail("The RMS visualization did not respond to the impulse");
    return heardOutput[0] && heardOutput[1] ? 0 : fail("The impulse produced no detectable stereo output");
}
