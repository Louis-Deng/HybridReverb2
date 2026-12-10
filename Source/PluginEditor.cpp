#include "PluginEditor.h"

namespace
{
namespace palette = ReverbPalette;

struct Cards
{
    explicit Cards(juce::Rectangle<int> bounds)
    {
        auto controls = bounds.reduced(15, 0).withTrimmedTop(48).withHeight(342);
        early = controls.removeFromLeft(151);
        controls.removeFromLeft(9);
        output = controls.removeFromRight(150);
        controls.removeFromRight(9);
        late = controls;
    }

    juce::Rectangle<int> early, late, output;
};
} // namespace

HybridrevjoAudioProcessorEditor::NightLookAndFeel::NightLookAndFeel()
{
    setColour(juce::Label::textColourId, palette::text);
    setColour(juce::Slider::textBoxTextColourId, palette::muted);
    setColour(juce::Slider::textBoxBackgroundColourId, palette::panel);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxHighlightColourId, palette::track);
    setColour(juce::TextEditor::focusedOutlineColourId, palette::comb);
    setColour(juce::ComboBox::backgroundColourId, palette::panel);
    setColour(juce::ComboBox::outlineColourId, palette::track);
    setColour(juce::ComboBox::textColourId, palette::text);
    setColour(juce::ComboBox::arrowColourId, palette::early);
    setColour(juce::PopupMenu::backgroundColourId, palette::card);
    setColour(juce::PopupMenu::textColourId, palette::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, palette::track);
    setColour(juce::PopupMenu::highlightedTextColourId, palette::text);
    setColour(juce::TextButton::buttonColourId, palette::track);
    setColour(juce::TextButton::buttonOnColourId, palette::track.interpolatedWith(palette::early, 0.18f));
    setColour(juce::TextButton::textColourOffId, palette::text);
    setColour(juce::TextButton::textColourOnId, palette::text);
}

void HybridrevjoAudioProcessorEditor::NightLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width,
                                                                         int height, float position, float startAngle,
                                                                         float endAngle, juce::Slider& slider)
{
    const auto diameter = juce::jmax(0.0f, juce::jmin(60.0f, static_cast<float>(juce::jmin(width, height) - 8)));
    const auto center = juce::Point<float>(x + width * 0.5f, y + height * 0.5f);
    const auto radius = diameter * 0.5f;
    const auto body = juce::Rectangle<float>(diameter - 9.0f, diameter - 9.0f).withCentre(center);
    const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
    const auto angle = juce::jmap(position, startAngle, endAngle);
    const juce::PathStrokeType stroke(2.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    g.setColour(palette::panel);
    g.fillEllipse(body);
    juce::Path track;
    track.addCentredArc(center.x, center.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour(palette::track);
    g.strokePath(track, stroke);

    if (position > 0.0f)
    {
        juce::Path fill;
        fill.addCentredArc(center.x, center.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour(accent);
        g.strokePath(fill, stroke);
    }

    g.setColour(accent);
    const auto pointer = center.getPointOnCircumference(radius * 0.61f, angle);
    g.drawLine(juce::Line<float>(center.getPointOnCircumference(radius * 0.24f, angle), pointer), 2.0f);
}

HybridrevjoAudioProcessorEditor::HybridrevjoAudioProcessorEditor(HybridrevjoAudioProcessor& processor,
                                                                 juce::AudioProcessorValueTreeState& parameterState)
    : AudioProcessorEditor(&processor), ComponentMovementWatcher(this), state(parameterState),
      meterPanel(processor.getReverbMeters())
{
    setLookAndFeel(&theme);
    setOpaque(true);
    setResizable(false, false);

    room.setTitle("Room impulse response");
    room.addItemList({"Aula Carolina", "Lecture", "Meeting", "Office", "Stairway"}, 1);
    roomLabel.setText("Room", juce::dontSendNotification);
    roomLabel.setColour(juce::Label::textColourId, palette::early);
    roomLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(roomLabel);
    addAndMakeVisible(room);
    sliderBindings.reserve(10);
    setupKnob(earlyMix.slider, earlyMix.caption, "IR Mix", ParameterManager::earlyReflectionsMixID, palette::early);
    setupKnob(lateMix.slider, lateMix.caption, "Late Mix", ParameterManager::lateReverbMixID, palette::allPass);
    const auto addKnob = [&](Knob& knob, const char* title, const char* id, juce::Colour colour)
    { setupKnob(knob.slider, knob.caption, title, id, colour); };
    addKnob(decay, "Decay Time", "02-t60", palette::comb);
    addKnob(modulationAmount, "Mod Amount", "03-modamp", palette::comb);
    addKnob(modulationRate, "Mod Rate", "04-modspd", palette::comb);
    addKnob(damping, "Damping", "05-damping", palette::comb);
    addKnob(matrixRotation, "Matrix Rotation", ParameterManager::matrixRotationSpeedID, palette::matrix);
    addKnob(dryWet, "Dry/Wet Mix", "00-allmix", palette::text);
    addKnob(bleed, "Stereo Bleed", ParameterManager::stereoBleedID, palette::muted);
    addKnob(bleedDelay, "Bleed Delay", ParameterManager::bleedDelayID, palette::muted);

    addAndMakeVisible(meterPanel);
    setSize(660, 690);
}

HybridrevjoAudioProcessorEditor::~HybridrevjoAudioProcessorEditor()
{
    releaseEditorResources();
    setLookAndFeel(nullptr);
}

// Attachments fetch the latest host values when the view becomes visible again.
void HybridrevjoAudioProcessorEditor::componentVisibilityChanged()
{
    if (!isShowing())
    {
        releaseEditorResources();
        return;
    }

    roomAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state, "de-menuitem", room);
    for (auto& binding : sliderBindings)
        binding.attachment = std::make_unique<SliderAttachment>(state, binding.id, binding.slider);
    meterPanel.setActive(true);
}

void HybridrevjoAudioProcessorEditor::releaseEditorResources()
{
    meterPanel.setActive(false);
    room.hidePopup();
    roomAttachment.reset();
    for (auto& binding : sliderBindings)
        binding.attachment.reset();
}

void HybridrevjoAudioProcessorEditor::setupKnob(juce::Slider& slider, juce::Label& caption, const char* title,
                                                const char* id, juce::Colour colour)
{
    slider.setTitle(state.getParameter(id)->getName(64));
    slider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 88, 20);
    slider.setColour(juce::Slider::rotarySliderFillColourId, colour);
    caption.setText(title, juce::dontSendNotification);
    caption.setColour(juce::Label::textColourId, colour);
    caption.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(slider);
    addAndMakeVisible(caption);
    sliderBindings.push_back({id, slider, nullptr});
}

void HybridrevjoAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(palette::background);
    g.setColour(palette::text);
    g.setFont(palette::font(22.0f));
    g.drawText("Louis Hybrid Reverb", 15, 5, getWidth() - 30, 37, juce::Justification::centredLeft);

    const Cards cards(getLocalBounds());
    const auto drawCard = [&](juce::Rectangle<int> bounds, const char* title)
    {
        g.setColour(palette::card);
        g.fillRoundedRectangle(bounds.toFloat(), 7.0f);
        g.setColour(palette::text);
        g.setFont(palette::font(15.0f));
        g.drawText(title, bounds.reduced(11, 4).removeFromTop(27), juce::Justification::centredLeft);
    };
    drawCard(cards.early, "Early Reflections");
    drawCard(cards.late, "Late Reverb");
    drawCard(cards.output, "Output");
}

void HybridrevjoAudioProcessorEditor::placeKnob(juce::Slider& slider, juce::Label& caption, juce::Rectangle<int> bounds)
{
    caption.setBounds(bounds.removeFromTop(21));
    slider.setBounds(bounds.reduced(2, 0));
}

void HybridrevjoAudioProcessorEditor::resized()
{
    Cards cards(getLocalBounds());
    auto early = cards.early.reduced(10, 0).withTrimmedTop(51);
    roomLabel.setBounds(early.removeFromTop(22));
    room.setBounds(early.removeFromTop(30));
    early.removeFromTop(36);
    placeKnob(earlyMix.slider, earlyMix.caption, early.removeFromTop(117));

    auto late = cards.late.reduced(7, 0).withTrimmedTop(50);
    auto top = late.removeFromTop(112);
    late.removeFromTop(29);
    auto bottom = late.removeFromTop(112);
    const auto width = top.getWidth() / 3;
    placeKnob(lateMix.slider, lateMix.caption, top.removeFromLeft(width));
    placeKnob(decay.slider, decay.caption, top.removeFromLeft(width));
    placeKnob(damping.slider, damping.caption, top);
    placeKnob(modulationAmount.slider, modulationAmount.caption, bottom.removeFromLeft(width));
    placeKnob(modulationRate.slider, modulationRate.caption, bottom.removeFromLeft(width));
    placeKnob(matrixRotation.slider, matrixRotation.caption, bottom);

    auto output = cards.output.reduced(8, 0).withTrimmedTop(35);
    placeKnob(dryWet.slider, dryWet.caption, output.removeFromTop(99));
    placeKnob(bleed.slider, bleed.caption, output.removeFromTop(99));
    placeKnob(bleedDelay.slider, bleedDelay.caption, output.removeFromTop(99));

    meterPanel.setBounds(15, getHeight() - 285, getWidth() - 30, 270);
}
