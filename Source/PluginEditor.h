#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ReverbMeterPanel.h"
#include "SignalMeterPanel.h"

class HybridrevjoAudioProcessorEditor final : public juce::AudioProcessorEditor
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
        void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                              float position, float startAngle, float endAngle, juce::Slider&) override;
    };

    class RotaryControl : public juce::Slider
    {
    public:
        void setCaption(juce::Label&, juce::String);
        void mouseEnter(const juce::MouseEvent&) override;
        void mouseExit(const juce::MouseEvent&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void focusGained(FocusChangeType) override;
        void focusLost(FocusChangeType) override;
        void valueChanged() override;

    private:
        void updateCaption();
        juce::Label* caption = nullptr;
        juce::String name;
        bool hovered = false, dragging = false, keyboardFocus = false;
    };

    class StageMixSlider final : public RotaryControl
    {
    public:
        double snapValue(double attemptedValue, DragMode dragMode) override
        {
            return dragMode != notDragging && std::abs(attemptedValue - 100.0) <= 2.0
                ? 100.0 : attemptedValue;
        }
    };

    class RoomOption final : public juce::ToggleButton
    {
    public:
        void setRT60(double seconds, double longest);
        void paintButton(juce::Graphics&, bool highlighted, bool down) override;

    private:
        juce::String rt60Label;
        float barFraction = 0.0f;
    };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    struct Knob
    {
        RotaryControl slider;
        juce::Label caption;
        std::unique_ptr<SliderAttachment> attachment;
    };

    struct StageMix
    {
        StageMixSlider slider;
        juce::Label caption;
        std::unique_ptr<SliderAttachment> attachment;
    };

    static void placeKnob(Knob&, juce::Rectangle<float> cell);
    void setupKnob(juce::AudioProcessorValueTreeState&, RotaryControl&, juce::Label&,
                   const char* title, const char* id, juce::Colour, std::unique_ptr<SliderAttachment>&);

    NightLookAndFeel theme;
    ReverbMeterPanel meterPanel;
    SignalMeterPanel signalMeterPanel;
    std::array<RoomOption, ConvolutionManager<float>::roomCount> roomOptions;
    std::unique_ptr<juce::ParameterAttachment> roomAttachment;
    StageMix earlyMix, lateMix;
    Knob dryWet, decay, modulationAmount, modulationRate, damping, matrixRotation, bleed, bleedDelay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HybridrevjoAudioProcessorEditor)
};
