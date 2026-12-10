#pragma once

#include "ReverbMeterState.h"

class ReverbGlowGraph
{
public:
    // Boundaries shared by the glow geometry, color transitions, and column headings.
    static constexpr std::array<float, 7> columnEdges{0.0f, 14.0f, 201.0f, 340.7f, 480.4f, 570.4f, 837.0f};
    static constexpr float width = columnEdges.back();
    using Brightness = std::array<float, ReverbMeterState::tapCount>;

    ReverbGlowGraph()
    {
        using Taps = ReverbMeterState;
        constexpr float dryHeight = 304.0f;
        constexpr float earlyHeight = 200.0f;
        constexpr float combMiddleHeight = 183.0f;
        constexpr float combOutputHeight = 158.0f;
        constexpr float matrixHeight = 116.0f;

        addGlow(Taps::dry, band(columnEdges[0], columnEdges[1], dryHeight, dryHeight), 1.0f, 1.0f);
        addGlow(Taps::early, band(columnEdges[1], columnEdges[2] + 13.3f, height, earlyHeight), 1.48f, 1.34f);

        addCombBank(Taps::firstCombInput, columnEdges[2], columnEdges[3], earlyHeight, combMiddleHeight);
        addCombBank(Taps::firstCombOutput, columnEdges[3], columnEdges[4], combMiddleHeight, combOutputHeight);
        addGlow(Taps::matrix, band(columnEdges[4] - 10.8f, columnEdges[5] + 13.0f, combOutputHeight, matrixHeight),
                1.75f, 1.35f);

        const auto allPassWidth = (width - columnEdges[5]) / Taps::allPassCount;
        for (int index = 0; index < Taps::allPassCount; ++index)
        {
            const auto left = columnEdges[5] + index * allPassWidth;
            const auto leftHeight = matrixHeight - index * 13.0f;
            addGlow(Taps::firstAllPass + index,
                    band(left - (index == 0 ? 0.0f : 7.0f), left + allPassWidth, leftHeight, leftHeight - 13.0f), 1.9f,
                    1.35f);
        }
    }

    void draw(juce::Graphics& g, juce::Rectangle<float> bounds, const Brightness& brightness)
    {
        if (bounds.isEmpty() ||
            std::none_of(brightness.begin(), brightness.end(), [](float level) { return level > 0; }))
            return;

        mask.clear(mask.getBounds());
        {
            juce::Graphics composite(mask);
            for (size_t tap = 0; tap < sprites.size(); ++tap)
            {
                if (brightness[tap] <= 0.0f)
                    continue;
                const auto& sprite = sprites[tap];
                composite.setOpacity(brightness[tap]);
                composite.drawImageAt(sprite.image, sprite.origin.x, sprite.origin.y);
            }
        }

        auto palette = juce::ColourGradient(juce::Colour(0xffa3f0d4), bounds.getX(), bounds.getY(),
                                            juce::Colour(0xffb9a2f5), bounds.getRight(), bounds.getY(), false);
        for (const auto& [x, color] : colorStops)
            palette.addColour(x / width, juce::Colour(color));

        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(bounds.toNearestInt());
        g.setGradientFill(palette);
        g.drawImageTransformed(
            mask,
            juce::AffineTransform::scale(bounds.getWidth() / mask.getWidth(), bounds.getHeight() / mask.getHeight())
                .translated(bounds.getX(), bounds.getY()),
            true);
    }

private:
    static constexpr float height = 208.0f;
    static constexpr float glowHeightScale = 0.68f;
    // Smaller horizontal samples let an isotropic JUCE blur spread farther sideways when enlarged.
    static constexpr int maskWidth = 101, maskHeight = 79;
    struct ColorStop
    {
        float x;
        juce::uint32 color;
    };
    static constexpr ColorStop colorStops[]{{14.0f, 0xff8be4cb},  {52.0f, 0xff63d4bc},  {118.0f, 0xff63d4bc},
                                            {194.0f, 0xff70cbd6}, {273.0f, 0xff77bfeb}, {393.0f, 0xff77bfeb},
                                            {452.0f, 0xff92bfd8}, {480.0f, 0xffb2c0c2}, {524.0f, 0xffefb36e},
                                            {539.0f, 0xffefb36e}, {583.0f, 0xffd2aabd}, {648.0f, 0xffb9a2f5}};

    struct Sprite
    {
        juce::Image image;
        juce::Point<int> origin;
    };

    static juce::Path band(float left, float right, float leftHeight, float rightHeight, float leftCentre = 0.0f,
                           float rightCentre = 0.0f)
    {
        juce::Path path;
        path.startNewSubPath(left, leftCentre - leftHeight * 0.5f);
        path.lineTo(right, rightCentre - rightHeight * 0.5f);
        path.lineTo(right, rightCentre + rightHeight * 0.5f);
        path.lineTo(left, leftCentre + leftHeight * 0.5f);
        path.closeSubPath();
        return path;
    }

    void addCombBank(int firstTap, float left, float right, float leftHeight, float rightHeight)
    {
        constexpr auto count = ReverbMeterState::combCount;
        constexpr auto rowFill = 0.81f / count;
        for (int row = 0; row < count; ++row)
        {
            const auto offset = (row + 0.5f) / count - 0.5f;
            addGlow(firstTap + row,
                    band(left, right, leftHeight * rowFill, rightHeight * rowFill, leftHeight * offset,
                         rightHeight * offset),
                    1.53f, 2.7f);
        }
    }

    void addGlow(int tap, juce::Path path, float widthScale, float heightScale)
    {
        const bool dry = tap == ReverbMeterState::dry;
        const auto centre = path.getBounds().getCentre();
        path.applyTransform(juce::AffineTransform::scale(widthScale, heightScale, centre.x, centre.y)
                                .scaled(maskWidth / width, glowHeightScale * maskHeight / height)
                                .translated(0.0f, maskHeight * 0.5f));

        const auto tile = path.getBounds().getSmallestIntegerContainer().expanded(dry ? 3 : 24);
        path.applyTransform(
            juce::AffineTransform::translation(-static_cast<float>(tile.getX()), -static_cast<float>(tile.getY())));
        const auto bounds = path.getBounds();
        juce::Image halo(juce::Image::SingleChannel, tile.getWidth(), tile.getHeight(), true,
                         juce::SoftwareImageType());
        juce::Image core(juce::Image::SingleChannel, tile.getWidth(), tile.getHeight(), true,
                         juce::SoftwareImageType());
        {
            juce::Graphics g(halo);
            g.setColour(juce::Colours::white.withAlpha(dry ? 0.18f : 0.48f));
            g.fillPath(path);
        }
        {
            juce::Graphics g(core);
            juce::ColourGradient falloff(juce::Colours::white.withAlpha(dry ? 0.65f : 0.72f), 0.5f, 0.5f,
                                         juce::Colours::transparentWhite, 1.0f, 0.5f, true);
            falloff.addColour(0.45, juce::Colours::white.withAlpha(0.52f));
            juce::FillType fill(falloff);
            fill.transform = juce::AffineTransform::scale(bounds.getWidth(), bounds.getHeight())
                                 .translated(bounds.getX(), bounds.getY());
            g.setFillType(fill);
            g.fillPath(path);
        }
        // The tiles only need blurring once. The paint pass composites them at the live RMS levels.
        if (!dry)
        {
            const bool early = tap == ReverbMeterState::early;
            halo.getPixelData()->applySingleChannelBoxBlurEffect(early ? 12 : 28);
            core.getPixelData()->applySingleChannelBoxBlurEffect(early ? 3 : 7);
        }
        {
            juce::Graphics g(halo);
            g.drawImageAt(core, 0, 0);
        }
        sprites[static_cast<size_t>(tap)] = {std::move(halo), tile.getPosition()};
    }

    std::array<Sprite, ReverbMeterState::tapCount> sprites;
    juce::Image mask{juce::Image::SingleChannel, maskWidth, maskHeight, true, juce::SoftwareImageType()};
};
