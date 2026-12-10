#pragma once

#include "ReverbMeterPanel.h"
#include "SignalMeterState.h"

class SignalMeterPanel final : public juce::Component, private juce::Timer
{
public:
    explicit SignalMeterPanel(SignalMeterState& source) : meters(source)
    {
        mode.setTitle("Input and output meter mode");
        mode.addItem("Peak", peak);
        mode.addItem("RMS", rms);
        mode.addItem("Voltage", voltage);
        mode.addItem("LUFS", lufs);
        mode.setSelectedId(peak, juce::dontSendNotification);
        mode.onChange = [this] { repaint(); };
        addAndMakeVisible(mode);
        addMouseListener(this, true);
    }

    ~SignalMeterPanel() override
    {
        stopTimer();
        if (active)
            meters.setVisible(false);
    }

    void parentHierarchyChanged() override { updateVisibility(); }
    void visibilityChanged() override { updateVisibility(); }

    std::function<void()> onLayoutChanged;

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

    void resized() override
    {
        mode.setBounds(getLocalBounds().reduced(7, 0).withTrimmedBottom(9).removeFromBottom(24));
    }

    void paint(juce::Graphics& g) override
    {
        namespace palette = ReverbPalette;
        const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const auto frame = bounds.withTrimmedTop(10.0f);
        g.setColour(palette::card);
        g.fillRoundedRectangle(frame, 7.0f);
        const juce::Rectangle<int> heading(9, 0, 40, 21);
        {
            juce::Graphics::ScopedSaveState clip(g);
            g.excludeClipRegion(heading.expanded(2, 0));
            g.setColour(juce::Colours::white.withAlpha(0.8f));
            g.drawRoundedRectangle(frame, 7.0f, 1.0f);
        }
        label(g, "Meters", heading.toFloat(), 14.0f, palette::text);

        const auto selection = mode.getSelectedId();
        const auto* units = selection == voltage ? "V RMS / 1 VFS" : selection == lufs ? "LUFS / 400 ms" : "dBFS";
        auto plot = bounds.reduced(7.0f, 0.0f).withTrimmedTop(37.0f).withBottom(static_cast<float>(mode.getY() - 6));
        label(g, units, plot.removeFromBottom(16.0f), 8.5f, palette::muted);
        const bool loudness = selection == lufs;
        const auto inputChannels = loudness ? 1 : juce::jmax(input.reading.channels, 1);
        const auto outputChannels = loudness ? 1 : juce::jmax(output.reading.channels, 1);
        const auto readoutRows = (juce::jmax(inputChannels, outputChannels) + 1) / 2;
        const auto readouts = plot.removeFromBottom(juce::jmax(18.0f, 10.0f * readoutRows));
        plot.removeFromBottom(10.0f);

        constexpr float axisWidth = 28.0f;
        const auto portWidth = (plot.getWidth() - axisWidth) * 0.5f;
        const auto inputBounds = plot.removeFromLeft(portWidth);
        drawAxis(g, plot.removeFromLeft(axisWidth), selection);
        const bool showValues = isMouseOver(true);
        drawPort(g, inputBounds, readouts.withX(inputBounds.getX()).withWidth(portWidth), "Input", input,
                 palette::early, selection, inputChannels, showValues);
        drawPort(g, plot, readouts.withX(plot.getX()).withWidth(portWidth), "Output", output, palette::comb, selection,
                 outputChannels, showValues);
    }

private:
    enum Mode
    {
        peak = 1,
        rms,
        voltage,
        lufs
    };
    static constexpr float floorDb = -72.0f;
    static constexpr float ceilingDb = 3.0f;

    static float fraction(float db) { return juce::jlimit(0.0f, 1.0f, (db - floorDb) / (ceilingDb - floorDb)); }

    struct Display
    {
        bool update(SignalMeterState::Reading next, double now)
        {
            if (next.revision != reading.revision)
                lastUpdate = now;
            if (now - lastUpdate > 0.2)
            {
                next.peak = {};
                next.meanSquare = {};
                next.momentaryPower = 0.0f;
            }
            const bool changed = reading.peak != next.peak || reading.meanSquare != next.meanSquare ||
                                 reading.momentaryPower != next.momentaryPower || reading.channels != next.channels;
            reading = next;
            return changed;
        }

        SignalMeterState::Reading reading;
        double lastUpdate = 0.0;
    };

    void updateVisibility()
    {
        const bool showing = isShowing();
        if (active == showing)
            return;
        active = showing;
        meters.setVisible(showing);
        if (showing)
            startTimerHz(30);
        else
        {
            stopTimer();
            input = {};
            output = {};
        }
    }

    void timerCallback() override
    {
        const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const auto [nextInput, nextOutput] = meters.read();
        const bool layoutChanged =
            nextInput.channels != input.reading.channels || nextOutput.channels != output.reading.channels;
        if (layoutChanged)
        {
            input = {};
            output = {};
        }
        const bool inputChanged = input.update(nextInput, now);
        const bool outputChanged = output.update(nextOutput, now);
        if (layoutChanged && onLayoutChanged)
            onLayoutChanged();
        if (inputChanged || outputChanged || layoutChanged)
            repaint();
    }

    static void label(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> bounds, float size,
                      juce::Colour colour)
    {
        g.setFont(ReverbPalette::font(size));
        g.setColour(colour);
        g.drawText(text, bounds.toNearestInt(), juce::Justification::centred);
    }

    static void drawAxis(juce::Graphics& g, juce::Rectangle<float> axis, int selection)
    {
        constexpr std::array<float, 9> ticks{3.0f, 0.0f, -6.0f, -12.0f, -24.0f, -36.0f, -48.0f, -60.0f, floorDb};
        const auto x = axis.getCentreX();
        g.setColour(ReverbPalette::muted.withAlpha(0.35f));
        g.drawVerticalLine(juce::roundToInt(x), axis.getY(), axis.getBottom());
        for (const auto db : ticks)
        {
            const auto y = axis.getBottom() - axis.getHeight() * fraction(db);
            juce::String text;
            if (db == floorDb)
                text = selection == voltage ? "0" : juce::String::fromUTF8("-∞");
            else if (selection == voltage)
                text = juce::String(juce::Decibels::decibelsToGain(db), db > -12.0f ? 2 : 3);
            else
                text = (db > 0.0f ? "+" : "") + juce::String(static_cast<int>(db));
            if (selection != voltage && selection != lufs && db >= 0.0f)
                text << " dB";

            g.setColour(ReverbPalette::card);
            g.fillRect(juce::Rectangle<float>(22.0f, 10.0f).withCentre({x, y}));
            g.setColour(ReverbPalette::muted.withAlpha(0.65f));
            g.drawHorizontalLine(juce::roundToInt(y), axis.getX(), x - 11.0f);
            g.drawHorizontalLine(juce::roundToInt(y), x + 11.0f, axis.getRight());
            label(g, text, {axis.getX(), y - 5.0f, axis.getWidth(), 10.0f}, 8.0f, ReverbPalette::muted);
        }
    }

    static void drawPort(juce::Graphics& g, juce::Rectangle<float> bars, juce::Rectangle<float> readouts,
                         const char* title, const Display& display, juce::Colour colour, int selection, int channels,
                         bool showValues)
    {
        namespace palette = ReverbPalette;
        const bool loudness = selection == lufs;
        const auto width = bars.getWidth() / channels;
        const auto readoutColumns = juce::jmin(channels, 2);
        const auto readoutWidth = readouts.getWidth() / readoutColumns;
        const auto readoutHeight = readouts.getHeight() / ((channels + readoutColumns - 1) / readoutColumns);
        for (int channel = 0; channel < channels; ++channel)
        {
            const auto lane = bars.removeFromLeft(width);
            const auto gain =
                selection == peak ? display.reading.peak[channel] : std::sqrt(display.reading.meanSquare[channel]);
            const auto power = display.reading.momentaryPower;
            const auto db = loudness ? (power > 0.0f ? -0.691f + 10.0f * std::log10(power) : floorDb)
                                     : juce::Decibels::gainToDecibels(gain, floorDb);
            if (showValues)
            {
                const auto value = selection == voltage ? juce::String(gain, 3)
                                   : db <= floorDb      ? juce::String::fromUTF8("-∞")
                                                        : juce::String(db, 1);
                const juce::Rectangle<float> number(readouts.getX() + readoutWidth * (channel % readoutColumns),
                                                    readouts.getY() + readoutHeight * (channel / readoutColumns),
                                                    readoutWidth, readoutHeight);
                label(g, value, number, 7.5f, palette::text);
            }

            const auto track = lane.withSizeKeepingCentre(juce::jmin(14.0f, width - 2.0f), lane.getHeight());
            g.setColour(palette::track);
            g.fillRoundedRectangle(track, 2.0f);
            g.setColour(!loudness && selection != voltage && db > 0.0f ? juce::Colour(0xffff8f85) : colour);
            g.fillRoundedRectangle(track.withTrimmedTop(track.getHeight() * (1.0f - fraction(db))), 2.0f);
        }
        if (!showValues)
            label(g, title, readouts, 9.0f, palette::text);
    }

    SignalMeterState& meters;
    juce::ComboBox mode;
    Display input, output;
    bool active = false;
};
