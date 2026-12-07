#pragma once

#include "ReverbMeterState.h"

namespace ReverbPalette
{
inline const juce::Colour background { 0xff171b1c };
inline const juce::Colour card       { 0xff222829 };
inline const juce::Colour panel     { 0xff111718 };
inline const juce::Colour track     { 0xff343e3f };
inline const juce::Colour text      { 0xffeaf0ee };
inline const juce::Colour muted     { 0xffa6b6b2 };
inline const juce::Colour early     { 0xff63d4bc };
inline const juce::Colour comb      { 0xff77bfeb };
inline const juce::Colour matrix    { 0xffefb36e };
inline const juce::Colour allPass   { 0xffb9a2f5 };

inline juce::Font font(float height = 13.0f)
{
    return juce::Font(juce::FontOptions(height));
}
}

class ReverbMeterPanel final : public juce::Component, private juce::Timer
{
public:
    explicit ReverbMeterPanel(ReverbMeterState& source) : meters(source)
    {
        setTitle("Reverb RMS visualization");
        view.setClickingTogglesState(true);
        view.setToggleState(true, juce::dontSendNotification);
        view.setTooltip("Switch between the Glow graph and per-channel RMS meters");
        view.onClick = [this]
        {
            view.setButtonText(view.getToggleState() ? "Glow graph" : "RMS meters");
            repaint();
        };
        addAndMakeVisible(view);
    }

    ~ReverbMeterPanel() override
    {
        stopTimer();
        if (active)
            meters.setVisible(false);
    }

    void visibilityChanged() override { updateVisibility(); }
    void parentHierarchyChanged() override { updateVisibility(); }

    void resized() override
    {
        view.setBounds(getWidth() - 105, 6, 97, 25);
    }

    void paint(juce::Graphics& g) override
    {
        namespace palette = ReverbPalette;
        auto area = getLocalBounds().toFloat();
        g.setColour(palette::panel);
        g.fillRoundedRectangle(area, 7.0f);

        const bool showGlow = view.getToggleState();
        const auto header = area.removeFromTop(34.0f);
        if (!showGlow)
            label(g, "RMS  /  dBFS", header.reduced(11.0f, 0.0f), juce::Justification::centredLeft);

        area.reduce(showGlow ? 2.0f : 8.0f, 0.0f);
        area.removeFromBottom(5.0f);
        const auto width = area.getWidth();
        auto earlyBox = area.removeFromLeft(width * 0.15f);
        auto combBox = area.removeFromLeft(width * 0.39f);
        auto matrixBox = area.removeFromLeft(width * 0.15f);
        auto allPassBox = area;
        const auto earlyHeading = earlyBox.removeFromTop(19.0f);
        const auto combHeading = combBox.removeFromTop(19.0f);
        const auto matrixHeading = matrixBox.removeFromTop(19.0f);
        const auto allPassHeading = allPassBox.removeFromTop(19.0f);

        {
            juce::Graphics::ScopedSaveState clip(g);
            const auto bounds = earlyBox.getUnion(allPassBox);
            g.reduceClipRegion(bounds.toNearestInt());

            drawVertical(g, earlyBox, ReverbMeterState::early, palette::early, showGlow);
            drawVertical(g, matrixBox, ReverbMeterState::matrix, palette::matrix, showGlow);
            const auto apWidth = allPassBox.getWidth() / ReverbMeterState::allPassCount;
            for (int index = 0; index < ReverbMeterState::allPassCount; ++index)
            {
                const auto box = allPassBox.removeFromLeft(apWidth);
                drawVertical(g, box, ReverbMeterState::firstAllPass + index, palette::allPass, showGlow);
            }

            const auto rowHeight = combBox.getHeight() / ReverbMeterState::combCount;
            for (int index = 0; index < ReverbMeterState::combCount; ++index)
            {
                const auto row = combBox.removeFromTop(rowHeight);
                const auto tap = ReverbMeterState::firstComb + index;
                if (showGlow)
                {
                    const auto level = fraction(combined[tap].db);
                    drawGlow(g, row.withSizeKeepingCentre(row.getWidth() * level * 2.15f, rowHeight * 4.7f),
                             palette::comb, 0.55f * std::sqrt(level));
                }
                else
                {
                    auto tracks = row.reduced(4.0f, 1.0f);
                    label(g, juce::String(index + 1), tracks.removeFromLeft(19.0f), juce::Justification::centred);
                    for (int channel = 0; channel < channelCount; ++channel)
                    {
                        auto track = tracks.removeFromTop(rowHeight / channelCount - 1.0f);
                        track.removeFromBottom(1.0f);
                        drawBar(g, track, levels[channel][tap].db, palette::comb, false);
                    }
                }
            }
        }

        label(g, "IR wet", earlyHeading, juce::Justification::centred, palette::early);
        label(g, "LBCF delays", combHeading, juce::Justification::centred, palette::comb);
        label(g, "Matrix", matrixHeading, juce::Justification::centred, palette::matrix);
        label(g, "All-pass", allPassHeading, juce::Justification::centred, palette::allPass);
    }

private:
    static constexpr float floorDb = -72.0f;

    struct Envelope
    {
        float db = floorDb;
        double holdUntil = 0.0;

        bool update(float power, bool muted, double now, double previous)
        {
            const auto old = db;
            const auto next = std::isfinite(power) && power > 0.0f
                ? juce::jmax(floorDb, 10.0f * std::log10(power)) : floorDb;
            if (muted)
            {
                db = floorDb;
                holdUntil = now;
            }
            else if (next >= db)
            {
                db = next;
                holdUntil = now + 0.15;
            }
            else
            {
                const auto fallTime = juce::jmax(0.0, now - juce::jmax(previous, holdUntil));
                db = juce::jmax(next, db - static_cast<float>(24.0 * fallTime));
            }
            return db != old;
        }
    };

    void updateVisibility()
    {
        const bool showing = isShowing();
        if (showing == active)
            return;
        active = showing;
        meters.setVisible(active);
        if (active)
        {
            previousFrame = lastAudioFrame = juce::Time::getMillisecondCounterHiRes() / 1000.0;
            startTimerHz(30);
        }
        else
        {
            stopTimer();
            levels = {};
            combined = {};
        }
    }

    void timerCallback() override
    {
        const auto now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        const auto revision = meters.frameRevision();
        if (revision != lastRevision)
        {
            lastRevision = revision;
            lastAudioFrame = now;
        }
        const bool fresh = now - lastAudioFrame <= 0.12;
        const auto channels = juce::jlimit(1, ReverbMeterState::maxChannels, meters.channels());
        bool changed = channelCount != channels;
        channelCount = channels;
        for (int tap = 0; tap < ReverbMeterState::tapCount; ++tap)
        {
            const auto muted = meters.isMuted(tap);
            float powerSum = 0.0f;
            for (int channel = 0; channel < channelCount; ++channel)
            {
                const auto power = fresh ? meters.meanSquare(channel, tap) : 0.0f;
                powerSum += power;
                changed |= levels[channel][tap].update(power, muted, now, previousFrame);
            }
            changed |= combined[tap].update(powerSum / static_cast<float>(channelCount), muted, now, previousFrame);
        }
        previousFrame = now;
        if (changed)
            repaint();
    }

    static float fraction(float db) { return juce::jlimit(0.0f, 1.0f, (db - floorDb) / -floorDb); }

    static void label(juce::Graphics& g, const juce::String& name, juce::Rectangle<float> bounds,
                      juce::Justification align, juce::Colour colour = ReverbPalette::muted)
    {
        g.setColour(colour);
        g.setFont(ReverbPalette::font(12.0f));
        g.drawText(name, bounds.toNearestInt(), align);
    }

    static void drawGlow(juce::Graphics& g, juce::Rectangle<float> box, juce::Colour colour, float alpha)
    {
        if (alpha <= 0.0f || box.isEmpty())
            return;
        juce::Graphics::ScopedSaveState scope(g);
        g.addTransform(juce::AffineTransform::scale(box.getWidth(), box.getHeight())
                           .translated(box.getX(), box.getY()));
        const auto tint = colour.withAlpha(alpha);
        juce::ColourGradient gradient(tint, 0.5f, 0.5f, tint.withAlpha(0.0f), 1.0f, 0.5f, true);
        gradient.addColour(0.52, tint.withMultipliedAlpha(0.66f));
        g.setGradientFill(gradient);
        g.fillEllipse(0.0f, 0.0f, 1.0f, 1.0f);
    }

    static void drawBar(juce::Graphics& g, juce::Rectangle<float> track, float db,
                        juce::Colour colour, bool vertical)
    {
        g.setColour(ReverbPalette::track);
        g.fillRoundedRectangle(track, 2.0f);
        g.setColour(db > 0.0f ? juce::Colour(0xffff8f85) : colour);
        const auto level = fraction(db);
        g.fillRoundedRectangle(vertical ? track.removeFromBottom(track.getHeight() * level)
                                        : track.removeFromLeft(track.getWidth() * level), 2.0f);
    }

    void drawVertical(juce::Graphics& g, juce::Rectangle<float> box, int tap,
                      juce::Colour colour, bool showGlow) const
    {
        if (showGlow)
        {
            const auto level = fraction(combined[tap].db);
            drawGlow(g, box.withSizeKeepingCentre(box.getWidth() * 2.1f, box.getHeight() * level * 1.65f),
                     colour, 0.55f * std::sqrt(level));
            return;
        }

        auto bottom = box.removeFromBottom(15.0f);
        box.reduce(3.0f, 0.0f);
        const auto trackWidth = juce::jmin(12.0f, box.getWidth() / channelCount - 2.0f);
        auto tracks = box.withSizeKeepingCentre(channelCount * (trackWidth + 2.0f), box.getHeight());
        for (int channel = 0; channel < channelCount; ++channel)
            drawBar(g, tracks.removeFromLeft(trackWidth + 2.0f).withTrimmedRight(2.0f),
                    levels[channel][tap].db, colour, true);
        const auto caption = tap >= ReverbMeterState::firstAllPass
            ? juce::String(tap - ReverbMeterState::firstAllPass + 1)
            : (channelCount == 2 ? juce::String("L  R") : juce::String("Mono"));
        label(g, caption, bottom, juce::Justification::centred);
    }

    ReverbMeterState& meters;
    juce::TextButton view { "Glow graph" };
    std::array<std::array<Envelope, ReverbMeterState::tapCount>, ReverbMeterState::maxChannels> levels {};
    std::array<Envelope, ReverbMeterState::tapCount> combined {};
    double previousFrame = 0.0, lastAudioFrame = 0.0;
    unsigned lastRevision = 0;
    int channelCount = 2;
    bool active = false;
};
