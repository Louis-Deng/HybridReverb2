#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ReverbMeterPanel.h"

class HybridrevjoAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::ComponentMovementWatcher
{
public:
    HybridrevjoAudioProcessorEditor(HybridrevjoAudioProcessor&, juce::AudioProcessorValueTreeState&);
    ~HybridrevjoAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class NightLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        NightLookAndFeel();
        juce::Font getLabelFont(juce::Label&) override { return ReverbPalette::font(); }
        juce::Font getComboBoxFont(juce::ComboBox&) override { return ReverbPalette::font(); }
        juce::Font getTextButtonFont(juce::TextButton&, int) override { return ReverbPalette::font(); }
        void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float position, float startAngle,
                              float endAngle, juce::Slider&) override;
    };

    class StageMixSlider final : public juce::Slider
    {
    public:
        double snapValue(double attemptedValue, DragMode dragMode) override
        {
            return dragMode != notDragging && std::abs(attemptedValue - 100.0) <= 2.0 ? 100.0 : attemptedValue;
        }
    };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    struct Knob
    {
        juce::Slider slider;
        juce::Label caption;
    };

    struct StageMix
    {
        StageMixSlider slider;
        juce::Label caption;
    };

    static void placeKnob(juce::Slider&, juce::Label&, juce::Rectangle<int>);
    void setupKnob(juce::Slider&, juce::Label&, const char* title, const char* id, juce::Colour);
    void componentMovedOrResized(bool, bool) override {}
    void componentPeerChanged() override {}
    void componentVisibilityChanged() override;
    void releaseEditorResources();

    struct SliderBinding
    {
        const char* id;
        juce::Slider& slider;
        std::unique_ptr<SliderAttachment> attachment;
    };

    juce::AudioProcessorValueTreeState& state;

    NightLookAndFeel theme;
    ReverbMeterPanel meterPanel;
    juce::Label roomLabel;
    juce::ComboBox room;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> roomAttachment;
    StageMix earlyMix, lateMix;
    Knob dryWet, decay, modulationAmount, modulationRate, damping, matrixRotation, bleed, bleedDelay;

    std::vector<SliderBinding> sliderBindings;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HybridrevjoAudioProcessorEditor)
};
