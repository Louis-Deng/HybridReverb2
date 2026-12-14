#include "PluginEditor.h"

namespace
{
namespace palette = ReverbPalette;

constexpr auto earlyTitle = "Early Reflections";
constexpr auto lateTitle = "Late Reverb";
constexpr float panelGap = 9.0f;
constexpr float cellSize = 109.6f;
constexpr float pitch = cellSize + panelGap;
constexpr float gridLeft = 15.5f;
constexpr float frameTop = 80.5f;
constexpr float gridTop = frameTop + 20.0f;
constexpr float glowTop = 344.0f;
constexpr int glowWidth = 585;
constexpr int panelCorner = 7;
constexpr int meterWidth = 129;
constexpr int mixDialSize = 32;
constexpr int mainDialDiameter = 60;
constexpr int dialPadding = 8;
constexpr float dialStroke = 2.7f;
constexpr float knobFootprint = 88.0f;
constexpr int roomRowHeight = 19;

juce::Rectangle<float> cell(int column, int row)
{
    return {gridLeft + column * pitch, gridTop + row * pitch, cellSize, cellSize};
}

juce::Rectangle<float> topPanel(int first, int last)
{
    return cell(first, 0).getUnion(cell(last, 0)).withTop(frameTop);
}

juce::Path steppedPanel(juce::Rectangle<float> top, juce::Rectangle<float> bottom)
{
    juce::Path path;
    path.startNewSubPath(top.getTopLeft());
    path.lineTo(top.getTopRight());
    path.lineTo(top.getRight(), top.getBottom());
    path.lineTo(bottom.getRight(), top.getBottom());
    path.lineTo(bottom.getBottomRight());
    path.lineTo(bottom.getBottomLeft());
    path.lineTo(bottom.getX(), bottom.getY());
    path.lineTo(top.getX(), bottom.getY());
    path.closeSubPath();
    return path.createPathWithRoundedCorners(panelCorner);
}

juce::Rectangle<int> mixBounds(juce::Rectangle<float> panel)
{
    return juce::Rectangle<float>(mixDialSize, mixDialSize)
        .withCentre({panel.getRight() - 45.5f, frameTop})
        .toNearestInt();
}

juce::Rectangle<int> mixCaptionBounds(juce::Rectangle<int> dial)
{
    return {dial.getRight(), dial.getCentreY() - 7, 28, 14};
}
} // namespace

void HybridrevjoAudioProcessorEditor::RotaryControl::setCaption(juce::Label& label, juce::String text)
{
    caption = &label;
    name = std::move(text);
    updateCaption();
}

void HybridrevjoAudioProcessorEditor::RotaryControl::updateCaption()
{
    if (caption != nullptr)
        caption->setText(hovered || dragging || keyboardFocus ? getTextFromValue(getValue()) : name,
                         juce::dontSendNotification);
}

void HybridrevjoAudioProcessorEditor::RotaryControl::mouseEnter(const juce::MouseEvent& e)
{
    juce::Slider::mouseEnter(e);
    hovered = true;
    updateCaption();
}

void HybridrevjoAudioProcessorEditor::RotaryControl::mouseExit(const juce::MouseEvent& e)
{
    juce::Slider::mouseExit(e);
    hovered = false;
    updateCaption();
}

void HybridrevjoAudioProcessorEditor::RotaryControl::mouseDown(const juce::MouseEvent& e)
{
    juce::Slider::mouseDown(e);
    dragging = isEnabled() && e.mods.isLeftButtonDown() && !e.mods.isPopupMenu();
    if (dragging)
    {
        setMouseCursor(juce::MouseCursor::NoCursor);
        juce::MouseInputSource(e.source).showMouseCursor(juce::MouseCursor::NoCursor);
    }
    updateCaption();
}

void HybridrevjoAudioProcessorEditor::RotaryControl::mouseDrag(const juce::MouseEvent& e)
{
    juce::Slider::mouseDrag(e);
    if (dragging)
        juce::MouseInputSource(e.source).showMouseCursor(juce::MouseCursor::NoCursor);
}

void HybridrevjoAudioProcessorEditor::RotaryControl::mouseUp(const juce::MouseEvent& e)
{
    juce::Slider::mouseUp(e);
    if (dragging)
    {
        dragging = false;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        juce::MouseInputSource(e.source).forceMouseCursorUpdate();
    }
    hovered = isMouseOver();
    updateCaption();
}

void HybridrevjoAudioProcessorEditor::RotaryControl::focusGained(FocusChangeType cause)
{
    juce::Slider::focusGained(cause);
    keyboardFocus = cause != focusChangedByMouseClick;
    updateCaption();
}

void HybridrevjoAudioProcessorEditor::RotaryControl::focusLost(FocusChangeType cause)
{
    juce::Slider::focusLost(cause);
    keyboardFocus = false;
    updateCaption();
}

void HybridrevjoAudioProcessorEditor::RotaryControl::valueChanged()
{
    updateCaption();
}

void HybridrevjoAudioProcessorEditor::RoomOption::setRT60(double seconds, double longest)
{
    rt60Label = juce::String(seconds, 2) + " s";
    barFraction = static_cast<float>(seconds / longest);
    setDescription("RT60 " + rt60Label);
}

void HybridrevjoAudioProcessorEditor::RoomOption::paintButton(juce::Graphics& g, bool, bool)
{
    const auto area = getLocalBounds();
    const auto centreY = area.toFloat().getCentreY();
    const juce::Rectangle<float> ring(2.0f, centreY - 5.0f, 10.0f, 10.0f);
    const bool selected = getToggleState();

    g.setColour(palette::panel);
    g.fillEllipse(ring);
    g.setColour(selected ? palette::early : palette::muted);
    g.drawEllipse(ring, 1.15f);
    if (selected)
        g.fillEllipse(ring.reduced(2.55f));

    g.setColour(juce::Colour(0xff438e80).withAlpha(0.5f));
    g.fillRoundedRectangle(16.0f, centreY - 7.5f, 129.0f * barFraction, 15.0f, 2.5f);

    g.setColour(palette::text);
    g.setFont(palette::font(13.0f));
    g.drawText(getButtonText(), area.withTrimmedLeft(20).withTrimmedRight(43), juce::Justification::centredLeft);
    g.setColour(palette::muted);
    g.setFont(palette::font(11.5f));
    g.drawText(rt60Label, area.withTrimmedLeft(145), juce::Justification::centredRight);

    if (hasKeyboardFocus(false))
    {
        g.setColour(palette::early.withAlpha(0.65f));
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 3.0f, 1.0f);
    }
}

HybridrevjoAudioProcessorEditor::NightLookAndFeel::NightLookAndFeel()
{
    setColour(juce::Label::textColourId, palette::text);
    setColour(juce::Slider::textBoxTextColourId, palette::muted);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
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
    const auto diameter =
        static_cast<float>(juce::jlimit(0, mainDialDiameter, juce::jmin(width, height) - dialPadding));
    const auto center = juce::Point<float>(x + width * 0.5f, y + height * 0.5f);
    const auto radius = diameter * 0.5f;
    const auto body = juce::Rectangle<float>(diameter - 9.0f, diameter - 9.0f).withCentre(center);
    const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
    const auto angle = juce::jmap(position, startAngle, endAngle);
    const juce::PathStrokeType stroke(dialStroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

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
                                                                 juce::AudioProcessorValueTreeState& state)
    : AudioProcessorEditor(&processor), meterPanel(processor.getReverbMeters()),
      signalMeterPanel(processor.getSignalMeters())
{
    setLookAndFeel(&theme);
    setOpaque(true);
    setResizable(false, false);

    using Rooms = ConvolutionManager<float>;
    const auto longestRT60 = Rooms::getLongestRT60Seconds();
    for (size_t index = 0; index < roomOptions.size(); ++index)
    {
        auto& option = roomOptions[index];
        option.setButtonText(Rooms::getRoomName(index));
        option.setRT60(Rooms::getRoomRT60Seconds(index), longestRT60);
        option.setRadioGroupId(1);
        option.setClickingTogglesState(false);
        option.onClick = [this, index] { roomAttachment->setValueAsCompleteGesture(static_cast<float>(index + 1)); };
        addAndMakeVisible(option);
    }
    roomAttachment = std::make_unique<juce::ParameterAttachment>(
        *state.getParameter("de-menuitem"),
        [this](float room)
        {
            const auto index = juce::roundToInt(room) - 1;
            if (juce::isPositiveAndBelow(index, static_cast<int>(roomOptions.size())))
                roomOptions[static_cast<size_t>(index)].setToggleState(true, juce::dontSendNotification);
        });
    roomAttachment->sendInitialUpdate();

    setupKnob(state, earlyMix.slider, earlyMix.caption, "Mix", ParameterManager::earlyReflectionsMixID, palette::early,
              earlyMix.attachment);
    setupKnob(state, lateMix.slider, lateMix.caption, "Mix", ParameterManager::lateReverbMixID, palette::allPass,
              lateMix.attachment);
    const auto addKnob = [&](Knob& knob, const char* title, const char* id, juce::Colour colour)
    { setupKnob(state, knob.slider, knob.caption, title, id, colour, knob.attachment); };
    addKnob(decay, "Decay Time", "02-t60", palette::comb);
    addKnob(modulationAmount, "Mod Amount", "03-modamp", palette::comb);
    addKnob(modulationRate, "Mod Rate", "04-modspd", palette::comb);
    addKnob(damping, "Damping", "05-damping", palette::comb);
    addKnob(matrixRotation, "Matrix Rotation", ParameterManager::matrixRotationSpeedID, palette::matrix);
    addKnob(dryWet, "Dry/Wet Mix", "00-allmix", palette::text);
    addKnob(bleed, "Stereo Bleed", ParameterManager::stereoBleedID, palette::muted);
    addKnob(bleedDelay, "Bleed Delay", ParameterManager::bleedDelayID, palette::muted);

    addAndMakeVisible(meterPanel);
    addAndMakeVisible(signalMeterPanel);
    signalMeterPanel.onLayoutChanged = [this] { resized(); };
    setSize(15 + glowWidth + static_cast<int>(panelGap) + meterWidth + 15, 629);
}

HybridrevjoAudioProcessorEditor::~HybridrevjoAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void HybridrevjoAudioProcessorEditor::setupKnob(juce::AudioProcessorValueTreeState& state, RotaryControl& slider,
                                                juce::Label& caption, const char* title, const char* id,
                                                juce::Colour colour, std::unique_ptr<SliderAttachment>& attachment)
{
    addAndMakeVisible(slider);
    slider.setTitle(state.getParameter(id)->getName(64));
    slider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.setVelocityModeParameters(1.0, 1, 0.0, false);
    slider.setWantsKeyboardFocus(true);
    slider.setColour(juce::Slider::rotarySliderFillColourId, colour);
    slider.setCaption(caption, title);
    caption.setInterceptsMouseClicks(false, false);
    caption.setColour(juce::Label::textColourId, colour);
    caption.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(caption);
    attachment = std::make_unique<SliderAttachment>(state, id, slider);
}

void HybridrevjoAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(palette::background);
    g.setColour(palette::text);
    g.setFont(palette::font(22.0f));
    g.drawText("Louis Hybrid Reverb", 15, 5, getWidth() - 30, 37, juce::Justification::centredLeft);

    const auto drawPanel =
        [&](const juce::Path& outline, juce::Rectangle<float> headerBounds, const char* title, bool hasMix)
    {
        const auto font = palette::font(14.0f);
        const auto titleWidth = juce::GlyphArrangement::getStringWidthInt(font, title);
        const juce::Rectangle<float> heading(headerBounds.getX() + 10, frameTop - 10, titleWidth + 2.0f, 20);
        g.setColour(palette::card);
        g.fillPath(outline);
        {
            juce::Graphics::ScopedSaveState clip(g);
            g.excludeClipRegion(heading.expanded(4.0f, 0.0f).getSmallestIntegerContainer());
            if (hasMix)
            {
                const auto dial = mixBounds(headerBounds);
                g.excludeClipRegion(dial.expanded(1, 0));
                g.excludeClipRegion(mixCaptionBounds(dial));
            }
            g.setColour(juce::Colours::white.withAlpha(0.8f));
            g.strokePath(outline, juce::PathStrokeType(1.0f));
        }
        g.setColour(palette::text);
        g.setFont(font);
        g.drawText(title, heading.toNearestInt(), juce::Justification::centredLeft);
    };
    const auto early = topPanel(0, 1);
    const auto late = topPanel(2, 3);
    const auto output = topPanel(4, 4);
    juce::Path earlyOutline;
    earlyOutline.addRoundedRectangle(early, panelCorner);
    drawPanel(earlyOutline, early, earlyTitle, true);
    drawPanel(steppedPanel(late, cell(0, 1).getUnion(cell(2, 1))), late, lateTitle, true);
    drawPanel(steppedPanel(output, cell(3, 1).getUnion(cell(4, 1))), output, "Output", false);
}

void HybridrevjoAudioProcessorEditor::placeKnob(Knob& knob, juce::Rectangle<float> area)
{
    auto footprint = area.withSizeKeepingCentre(knobFootprint, knobFootprint);
    constexpr float sliderSize = mainDialDiameter + dialPadding;
    const auto dialCentre =
        juce::Point<float>(footprint.getCentreX(), footprint.getY() + (mainDialDiameter + dialStroke) * 0.5f);
    knob.slider.setBounds(juce::Rectangle<float>(sliderSize, sliderSize).withCentre(dialCentre).toNearestInt());
    knob.caption.setBounds(footprint.removeFromBottom(18.0f).toNearestInt());
}

void HybridrevjoAudioProcessorEditor::resized()
{
    const auto early = topPanel(0, 1);
    const auto placeMix = [](StageMix& mix, juce::Rectangle<float> bounds)
    {
        const auto dial = mixBounds(bounds);
        mix.slider.setBounds(dial);
        mix.caption.setFont(palette::font(11.0f));
        mix.caption.setBorderSize({1, 2, 1, 2});
        mix.caption.setJustificationType(juce::Justification::centredLeft);
        mix.caption.setBounds(mixCaptionBounds(dial));
    };
    placeMix(earlyMix, early);
    placeMix(lateMix, topPanel(2, 3));

    juce::Rectangle<int> roomArea(36, juce::roundToInt(gridTop + 8.0f), 188,
                                  roomRowHeight * static_cast<int>(roomOptions.size()));
    for (auto& option : roomOptions)
        option.setBounds(roomArea.removeFromTop(roomRowHeight));

    placeKnob(decay, cell(2, 0));
    placeKnob(matrixRotation, cell(3, 0));
    placeKnob(dryWet, cell(4, 0));
    placeKnob(modulationAmount, cell(0, 1));
    placeKnob(modulationRate, cell(1, 1));
    placeKnob(damping, cell(2, 1));
    placeKnob(bleed, cell(3, 1));
    placeKnob(bleedDelay, cell(4, 1));

    meterPanel.setBounds(15, juce::roundToInt(glowTop), glowWidth, 270);
    signalMeterPanel.setBounds(609, 70, meterWidth, meterPanel.getBottom() - 70);
}
