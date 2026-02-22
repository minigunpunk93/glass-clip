/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
constexpr int clipLedLatchMs = 300;
constexpr float meterAttack = 0.42f;
constexpr float meterRelease = 0.11f;
constexpr float clipLedAttack = 0.6f;
constexpr float clipLedDecay = 0.16f;

float gainToMeterNormalised (float gain) noexcept
{
    const auto safeGain = juce::jmax (gain, 1.0e-6f);
    const auto dB = juce::Decibels::gainToDecibels (safeGain, -60.0f);
    return juce::jlimit (0.0f, 1.0f, (dB + 60.0f) / 60.0f);
}

float smoothTowards (float current, float target, float rate) noexcept
{
    return current + ((target - current) * rate);
}
} // namespace

GlassLookAndFeel::GlassLookAndFeel()
{
    setColour (juce::Label::textColourId, juce::Colour::fromRGB (216, 220, 226));
    setColour (juce::Slider::textBoxTextColourId, juce::Colour::fromRGB (226, 230, 236));
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour::fromRGB (19, 22, 28));
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colour::fromRGBA (120, 135, 160, 120));
    setColour (juce::TextButton::buttonColourId, juce::Colour::fromRGBA (42, 50, 60, 180));
    setColour (juce::TextButton::buttonOnColourId, juce::Colour::fromRGB (255, 148, 94));
    setColour (juce::TextButton::textColourOffId, juce::Colour::fromRGB (210, 218, 232));
    setColour (juce::TextButton::textColourOnId, juce::Colour::fromRGB (16, 20, 25));
}

void GlassLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                         int x,
                                         int y,
                                         int width,
                                         int height,
                                         float sliderPosProportional,
                                         float rotaryStartAngle,
                                         float rotaryEndAngle,
                                         juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x),
                                                static_cast<float> (y),
                                                static_cast<float> (width),
                                                static_cast<float> (height));

    const auto reduced = bounds.reduced (width * 0.1f, height * 0.1f);
    const auto radius = juce::jmin (reduced.getWidth(), reduced.getHeight()) * 0.48f;
    const auto centre = reduced.getCentre();
    const auto isHeroKnob = static_cast<bool> (slider.getProperties().getWithDefault ("heroKnob", false));

    const auto ringThickness = isHeroKnob ? 12.0f : 10.0f;
    const auto start = rotaryStartAngle;
    const auto end = rotaryEndAngle;
    const auto angle = start + sliderPosProportional * (end - start);

    auto shadowColour = juce::Colours::black.withAlpha (isHeroKnob ? 0.42f : 0.34f);
    g.setColour (shadowColour);
    g.fillEllipse (juce::Rectangle<float> (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f).translated (0.0f, 2.0f));

    const auto base = juce::Colour::fromRGBA (17, 22, 30, 230);
    g.setColour (base);
    g.fillEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

    juce::Path backgroundArc;
    backgroundArc.addCentredArc (centre.x, centre.y,
                                 radius - ringThickness * 0.5f,
                                 radius - ringThickness * 0.5f,
                                 0.0f,
                                 start,
                                 end,
                                 true);

    g.setColour (juce::Colour::fromRGBA (53, 68, 84, 160));
    g.strokePath (backgroundArc, juce::PathStrokeType (ringThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path valueArc;
    valueArc.addCentredArc (centre.x, centre.y,
                            radius - ringThickness * 0.5f,
                            radius - ringThickness * 0.5f,
                            0.0f,
                            start,
                            angle,
                            true);

    juce::ColourGradient gradient (juce::Colour::fromRGB (255, 129, 79), centre.x, centre.y + radius,
                                   juce::Colour::fromRGB (255, 177, 130), centre.x, centre.y - radius,
                                   false);
    g.setGradientFill (gradient);
    g.strokePath (valueArc, juce::PathStrokeType (ringThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const auto pointerLength = isHeroKnob ? radius * 0.72f : radius * 0.67f;
    const auto pointerThickness = isHeroKnob ? 3.1f : 2.7f;
    juce::Path pointer;
    pointer.addRectangle (-pointerThickness * 0.5f, -pointerLength, pointerThickness, pointerLength);

    g.setColour (juce::Colour::fromRGB (245, 237, 230));
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

void GlassLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                             juce::Button& button,
                                             const juce::Colour&,
                                             bool isMouseOverButton,
                                             bool isButtonDown)
{
    const auto bounds = button.getLocalBounds().toFloat();
    auto background = juce::Colour::fromRGBA (40, 47, 59, 188);

    if (button.getToggleState())
        background = juce::Colour::fromRGB (255, 148, 94);

    if (isMouseOverButton && ! button.getToggleState())
        background = background.brighter (0.12f);

    if (isButtonDown)
        background = background.darker (0.08f);

    const auto isSegment = static_cast<bool> (button.getProperties().getWithDefault ("segmentButton", false));
    const auto cornerSize = isSegment ? 5.0f : 7.0f;

    g.setColour (juce::Colours::black.withAlpha (0.20f));
    g.fillRoundedRectangle (bounds.translated (0.0f, 1.0f), cornerSize);

    g.setColour (background);
    g.fillRoundedRectangle (bounds.reduced (0.4f), cornerSize);

    g.setColour (juce::Colour::fromRGBA (118, 134, 159, button.getToggleState() ? 75 : 105));
    g.drawRoundedRectangle (bounds.reduced (0.8f), cornerSize, 1.0f);
}

void GlassLookAndFeel::drawButtonText (juce::Graphics& g,
                                       juce::TextButton& button,
                                       bool,
                                       bool)
{
    const auto fontHeight = juce::jlimit (12.0f, 18.0f, button.getHeight() * 0.50f);
    juce::Font font { juce::FontOptions (fontHeight) };
    font.setBold (button.getToggleState());
    g.setFont (font);

    const auto colour = button.findColour (button.getToggleState()
                                               ? juce::TextButton::textColourOnId
                                               : juce::TextButton::textColourOffId);

    g.setColour (colour);
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (2), juce::Justification::centred, 1);
}

juce::Font GlassLookAndFeel::getLabelFont (juce::Label& label)
{
    const auto isSection = static_cast<bool> (label.getProperties().getWithDefault ("sectionLabel", false));
    juce::Font font { juce::FontOptions (isSection ? 16.0f : 14.5f) };
    font.setBold (isSection);
    return font;
}

juce::Font GlassLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    juce::Font font { juce::FontOptions (juce::jlimit (12.0f, 18.0f, buttonHeight * 0.48f)) };
    font.setBold (true);
    return font;
}

juce::Font GlassLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    juce::Font font { juce::FontOptions (14.0f) };
    font.setBold (true);
    return font;
}

//==============================================================================
GlassclipAudioProcessorEditor::GlassclipAudioProcessorEditor (GlassclipAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      snapshotAButton ("A"),
      snapshotBButton ("B"),
      copyAToBButton ("Copy A->B"),
      copyBToAButton ("Copy B->A"),
      qualityHelpButton ("?")
{
    setLookAndFeel (&glassLookAndFeel);

    setupKnob (driveSlider, driveLabel, "Drive", true);
    setupKnob (ceilingSlider, ceilingLabel, "Ceiling");
    setupKnob (mixSlider, mixLabel, "Mix");
    setupKnob (outputSlider, outputLabel, "Output");

    setupSegmentButton (oversamplingOffButton, "Off", 0);
    setupSegmentButton (oversampling2xButton, "2x", 1);
    setupSegmentButton (oversampling4xButton, "4x", 2);

    oversamplingLabel.setText ("Oversampling", juce::dontSendNotification);
    oversamplingLabel.setJustificationType (juce::Justification::centredLeft);
    oversamplingLabel.getProperties().set ("sectionLabel", true);
    addAndMakeVisible (oversamplingLabel);

    snapshotLabel.setText ("Snapshot", juce::dontSendNotification);
    snapshotLabel.setJustificationType (juce::Justification::centredLeft);
    snapshotLabel.getProperties().set ("sectionLabel", true);
    addAndMakeVisible (snapshotLabel);

    snapshotAButton.setRadioGroupId (9100);
    snapshotBButton.setRadioGroupId (9100);
    snapshotAButton.setClickingTogglesState (true);
    snapshotBButton.setClickingTogglesState (true);
    setupActionButton (snapshotAButton);
    setupActionButton (snapshotBButton);

    setupActionButton (copyAToBButton);
    setupActionButton (copyBToAButton);

    snapshotAButton.onClick = [this]
    {
        audioProcessor.switchToSnapshotA();
        updateSnapshotButtons();
    };

    snapshotBButton.onClick = [this]
    {
        audioProcessor.switchToSnapshotB();
        updateSnapshotButtons();
    };

    copyAToBButton.onClick = [this] { audioProcessor.copySnapshotAToB(); };
    copyBToAButton.onClick = [this] { audioProcessor.copySnapshotBToA(); };

    qualityHelpButton.setTooltip ("What does Oversampling do?");
    qualityHelpButton.onClick = [this]
    {
        qualityOverlayVisible = ! qualityOverlayVisible;
        repaint();
    };
    setupActionButton (qualityHelpButton);

    auto& apvts = audioProcessor.getAPVTS();

    driveAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::driveId, driveSlider);
    ceilingAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::ceilingId, ceilingSlider);
    mixAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::mixId, mixSlider);
    outputAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::outputId, outputSlider);

    oversamplingParameter = apvts.getParameter (GlassClipParameters::oversamplingId);
    oversamplingChoiceValue = apvts.getRawParameterValue (GlassClipParameters::oversamplingId);

    updateOversamplingButtonsFromParameter();
    updateSnapshotButtons();

    setResizable (true, true);
    setResizeLimits (450, 260, 900, 520);
    setSize (720, 380);

    startTimerHz (60);
}

GlassclipAudioProcessorEditor::~GlassclipAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void GlassclipAudioProcessorEditor::paint (juce::Graphics& g)
{
    juce::ColourGradient appBackground (juce::Colour::fromRGB (9, 12, 18), 0.0f, 0.0f,
                                        juce::Colour::fromRGB (12, 15, 21), 0.0f, static_cast<float> (getHeight()),
                                        false);
    appBackground.addColour (0.65, juce::Colour::fromRGB (8, 10, 15));
    g.setGradientFill (appBackground);
    g.fillAll();

    if (! panelBounds.isEmpty())
    {
        g.setColour (juce::Colours::black.withAlpha (0.30f));
        g.fillRoundedRectangle (panelBounds.toFloat().translated (0.0f, 2.0f), 14.0f);

        juce::ColourGradient panelGradient (juce::Colour::fromRGBA (24, 30, 40, 228),
                                            static_cast<float> (panelBounds.getX()),
                                            static_cast<float> (panelBounds.getY()),
                                            juce::Colour::fromRGBA (17, 22, 30, 232),
                                            static_cast<float> (panelBounds.getRight()),
                                            static_cast<float> (panelBounds.getBottom()),
                                            false);
        panelGradient.addColour (0.62, juce::Colour::fromRGBA (20, 27, 36, 230));

        g.setGradientFill (panelGradient);
        g.fillRoundedRectangle (panelBounds.toFloat(), 14.0f);

        g.setColour (juce::Colour::fromRGBA (112, 128, 155, 110));
        g.drawRoundedRectangle (panelBounds.toFloat(), 14.0f, 1.0f);
    }

    auto titleBounds = panelBounds.reduced (20, 12).removeFromTop (34);
    juce::Font titleFont { juce::FontOptions (34.0f) };
    titleFont.setBold (true);
    g.setFont (titleFont);
    g.setColour (juce::Colour::fromRGB (230, 236, 246));
    g.drawText ("GlassClip", titleBounds.removeFromLeft (220), juce::Justification::centredLeft);

    g.setColour (juce::Colour::fromRGB (188, 196, 210));
    juce::Font ledLabelFont { juce::FontOptions (13.0f) };
    ledLabelFont.setBold (true);
    g.setFont (ledLabelFont);
    g.drawText ("Clip", clipLedBounds.translated (-42, -1), juce::Justification::centredRight);

    const auto ledOff = juce::Colour::fromRGB (70, 22, 22);
    const auto ledOn = juce::Colour::fromRGB (255, 102, 76);
    const auto ledColour = ledOff.interpolatedWith (ledOn, juce::jlimit (0.0f, 1.0f, clipLedIntensity));

    g.setColour (ledColour.withAlpha (0.98f));
    g.fillEllipse (clipLedBounds.toFloat());
    g.setColour (juce::Colour::fromRGBA (20, 24, 30, 160));
    g.drawEllipse (clipLedBounds.toFloat(), 1.2f);

    auto drawMeterGroup = [&] (juce::Rectangle<int> bounds,
                               const std::array<float, 2>& levels,
                               const juce::String& title,
                               juce::Colour meterColour)
    {
        g.setColour (juce::Colour::fromRGB (188, 196, 210));
        juce::Font meterTitleFont { juce::FontOptions (14.0f) };
        meterTitleFont.setBold (true);
        g.setFont (meterTitleFont);
        g.drawText (title, bounds.removeFromTop (20), juce::Justification::centredLeft);

        g.setColour (juce::Colour::fromRGBA (16, 20, 27, 180));
        g.fillRoundedRectangle (bounds.toFloat(), 8.0f);

        auto meterArea = bounds.reduced (6, 8);
        const auto gap = 6;
        const auto channelWidth = (meterArea.getWidth() - gap) / 2;

        for (int channel = 0; channel < 2; ++channel)
        {
            auto bar = meterArea.removeFromLeft (channelWidth);
            if (channel == 0)
                meterArea.removeFromLeft (gap);

            g.setColour (juce::Colour::fromRGBA (52, 60, 74, 130));
            g.fillRoundedRectangle (bar.toFloat(), 3.0f);

            const auto level = gainToMeterNormalised (levels[static_cast<size_t> (channel)]);
            const auto filledHeight = static_cast<int> (std::round (level * static_cast<float> (bar.getHeight())));
            auto fill = bar.withTop (bar.getBottom() - filledHeight);

            juce::ColourGradient fillGradient (meterColour.brighter (0.25f),
                                               static_cast<float> (fill.getX()),
                                               static_cast<float> (fill.getY()),
                                               meterColour.darker (0.25f),
                                               static_cast<float> (fill.getX()),
                                               static_cast<float> (fill.getBottom()),
                                               false);
            g.setGradientFill (fillGradient);
            g.fillRoundedRectangle (fill.toFloat(), 2.5f);
        }
    };

    drawMeterGroup (inputMeterBounds, displayedInputPeaks, "In", juce::Colour::fromRGB (97, 200, 255));
    drawMeterGroup (outputMeterBounds, displayedOutputPeaks, "Out", juce::Colour::fromRGB (255, 170, 110));

    if (qualityOverlayVisible)
    {
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillRoundedRectangle (qualityOverlayBounds.toFloat().translated (0.0f, 2.0f), 10.0f);

        juce::ColourGradient overlayGradient (juce::Colour::fromRGBA (25, 31, 40, 244),
                                              static_cast<float> (qualityOverlayBounds.getX()),
                                              static_cast<float> (qualityOverlayBounds.getY()),
                                              juce::Colour::fromRGBA (19, 23, 31, 244),
                                              static_cast<float> (qualityOverlayBounds.getRight()),
                                              static_cast<float> (qualityOverlayBounds.getBottom()),
                                              false);
        g.setGradientFill (overlayGradient);
        g.fillRoundedRectangle (qualityOverlayBounds.toFloat(), 10.0f);

        g.setColour (juce::Colour::fromRGBA (116, 130, 156, 140));
        g.drawRoundedRectangle (qualityOverlayBounds.toFloat(), 10.0f, 1.0f);

        auto textArea = qualityOverlayBounds.reduced (12);
        g.setColour (juce::Colour::fromRGB (226, 232, 242));
        juce::Font headingFont { juce::FontOptions (14.0f) };
        headingFont.setBold (true);
        g.setFont (headingFont);
        g.drawText ("Quality", textArea.removeFromTop (18), juce::Justification::centredLeft);

        const juce::String bodyText =
            "Oversampling runs clipping at a higher sample rate, then downsamples.\n"
            "Off: lowest CPU, 2x: cleaner highs, 4x: best anti-aliasing at higher CPU.";

        g.setColour (juce::Colour::fromRGB (192, 202, 218));
        juce::Font bodyFont { juce::FontOptions (12.5f) };
        g.setFont (bodyFont);
        g.drawFittedText (bodyText, textArea, juce::Justification::topLeft, 5, 1.05f);
    }
}

void GlassclipAudioProcessorEditor::resized()
{
    panelBounds = getLocalBounds().reduced (12);

    auto content = panelBounds.reduced (20, 14);
    auto topRow = content.removeFromTop (54);
    auto bottomRow = content.removeFromBottom (42);
    content.removeFromBottom (8);

    auto rightColumn = content.removeFromRight (108);
    content.removeFromRight (12);

    inputMeterBounds = rightColumn.removeFromTop ((rightColumn.getHeight() - 10) / 2);
    rightColumn.removeFromTop (10);
    outputMeterBounds = rightColumn;

    auto titleSpace = topRow.removeFromLeft (220);
    juce::ignoreUnused (titleSpace);

    auto topRight = topRow;
    clipLedBounds = topRight.removeFromRight (16).withSizeKeepingCentre (13, 13);
    topRight.removeFromRight (8);
    qualityHelpButton.setBounds (topRight.removeFromRight (24));

    const auto segmentWidth = juce::jmax (150, topRight.getWidth() / 2);
    auto segmentArea = topRight.removeFromRight (segmentWidth);
    const auto segmentLabelWidth = 122;
    oversamplingLabel.setBounds (segmentArea.removeFromLeft (segmentLabelWidth).reduced (0, 2));

    auto buttonsArea = segmentArea.reduced (0, 2);
    const auto buttonWidth = buttonsArea.getWidth() / 3;
    oversamplingOffButton.setBounds (buttonsArea.removeFromLeft (buttonWidth));
    oversampling2xButton.setBounds (buttonsArea.removeFromLeft (buttonWidth));
    oversampling4xButton.setBounds (buttonsArea);

    auto controlsArea = content;
    auto driveArea = controlsArea.removeFromLeft (static_cast<int> (controlsArea.getWidth() * 0.37f));
    controlsArea.removeFromLeft (12);

    auto layoutKnob = [] (juce::Rectangle<int> area, juce::Slider& slider, juce::Label& label)
    {
        label.setBounds (area.removeFromTop (24));
        slider.setBounds (area.reduced (2));
    };

    layoutKnob (driveArea.reduced (2), driveSlider, driveLabel);

    const auto secondaryGap = 8;
    const auto secondaryWidth = (controlsArea.getWidth() - (secondaryGap * 2)) / 3;

    auto ceilingArea = controlsArea.removeFromLeft (secondaryWidth);
    controlsArea.removeFromLeft (secondaryGap);
    auto mixArea = controlsArea.removeFromLeft (secondaryWidth);
    controlsArea.removeFromLeft (secondaryGap);

    layoutKnob (ceilingArea.reduced (2), ceilingSlider, ceilingLabel);
    layoutKnob (mixArea.reduced (2), mixSlider, mixLabel);
    layoutKnob (controlsArea.reduced (2), outputSlider, outputLabel);

    auto bottomContent = bottomRow;
    snapshotLabel.setBounds (bottomContent.removeFromLeft (90).reduced (0, 2));
    snapshotAButton.setBounds (bottomContent.removeFromLeft (38));
    bottomContent.removeFromLeft (6);
    snapshotBButton.setBounds (bottomContent.removeFromLeft (38));
    bottomContent.removeFromLeft (14);

    copyAToBButton.setBounds (bottomContent.removeFromLeft (95));
    bottomContent.removeFromLeft (8);
    copyBToAButton.setBounds (bottomContent.removeFromLeft (95));

    qualityOverlayBounds = qualityHelpButton.getBounds().withSizeKeepingCentre (285, 104).translated (-250, 30);
}

void GlassclipAudioProcessorEditor::timerCallback()
{
    if (audioProcessor.consumeClipFlag())
        clipLedHoldUntilMs = juce::Time::getMillisecondCounter() + clipLedLatchMs;

    bool shouldRepaintMeters = false;

    for (int channel = 0; channel < 2; ++channel)
    {
        auto& inDisplay = displayedInputPeaks[static_cast<size_t> (channel)];
        auto& outDisplay = displayedOutputPeaks[static_cast<size_t> (channel)];

        const auto inTarget = audioProcessor.getInputPeak (channel);
        const auto outTarget = audioProcessor.getOutputPeak (channel);

        const auto nextIn = smoothTowards (inDisplay, inTarget, inTarget > inDisplay ? meterAttack : meterRelease);
        const auto nextOut = smoothTowards (outDisplay, outTarget, outTarget > outDisplay ? meterAttack : meterRelease);

        shouldRepaintMeters = shouldRepaintMeters
                             || std::abs (nextIn - inDisplay) > 1.0e-4f
                             || std::abs (nextOut - outDisplay) > 1.0e-4f;

        inDisplay = nextIn;
        outDisplay = nextOut;
    }

    const auto now = juce::Time::getMillisecondCounter();
    const auto ledTarget = now < clipLedHoldUntilMs ? 1.0f : 0.0f;
    const auto rate = ledTarget > clipLedIntensity ? clipLedAttack : clipLedDecay;
    const auto nextClipLed = smoothTowards (clipLedIntensity, ledTarget, rate);

    const bool shouldRepaintLed = std::abs (nextClipLed - clipLedIntensity) > 1.0e-3f;
    clipLedIntensity = nextClipLed;

    updateOversamplingButtonsFromParameter();
    updateSnapshotButtons();

    if (shouldRepaintMeters)
        repaint (inputMeterBounds.getUnion (outputMeterBounds).expanded (2));

    if (shouldRepaintLed)
        repaint (clipLedBounds.expanded (2));
}

void GlassclipAudioProcessorEditor::setupKnob (juce::Slider& slider,
                                               juce::Label& label,
                                               const juce::String& text,
                                               bool isHeroKnob)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow,
                            false,
                            isHeroKnob ? 86 : 74,
                            isHeroKnob ? 27 : 24);

    slider.getProperties().set ("heroKnob", isHeroKnob);
    slider.setTextValueSuffix (text == "Mix" ? " %" : " dB");
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour::fromRGB (228, 233, 242));
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour::fromRGB (18, 22, 30));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour::fromRGBA (115, 129, 150, 110));
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, juce::Colour::fromRGB (214, 222, 234));
    addAndMakeVisible (label);
}

void GlassclipAudioProcessorEditor::setupSegmentButton (juce::TextButton& button,
                                                        const juce::String& text,
                                                        int index)
{
    button.setButtonText (text);
    button.setClickingTogglesState (true);
    button.setRadioGroupId (8700);
    button.getProperties().set ("segmentButton", true);
    addAndMakeVisible (button);

    button.onClick = [this, index]
    {
        setOversamplingChoiceFromUI (index);
    };
}

void GlassclipAudioProcessorEditor::setupActionButton (juce::TextButton& button)
{
    button.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    addAndMakeVisible (button);
}

void GlassclipAudioProcessorEditor::updateOversamplingButtonsFromParameter()
{
    int choice = 0;

    if (oversamplingChoiceValue != nullptr)
        choice = juce::jlimit (0, 2, static_cast<int> (std::lround (oversamplingChoiceValue->load (std::memory_order_relaxed))));
    else if (oversamplingParameter != nullptr)
        choice = juce::jlimit (0, 2, static_cast<int> (std::lround (oversamplingParameter->convertFrom0to1 (oversamplingParameter->getValue()))));

    if (choice == shownOversamplingChoice)
        return;

    shownOversamplingChoice = choice;

    oversamplingOffButton.setToggleState (choice == 0, juce::dontSendNotification);
    oversampling2xButton.setToggleState (choice == 1, juce::dontSendNotification);
    oversampling4xButton.setToggleState (choice == 2, juce::dontSendNotification);
}

void GlassclipAudioProcessorEditor::setOversamplingChoiceFromUI (int choiceIndex)
{
    if (oversamplingParameter == nullptr)
        return;

    const auto normalised = oversamplingParameter->convertTo0to1 (static_cast<float> (choiceIndex));

    oversamplingParameter->beginChangeGesture();
    oversamplingParameter->setValueNotifyingHost (normalised);
    oversamplingParameter->endChangeGesture();
}

void GlassclipAudioProcessorEditor::updateSnapshotButtons()
{
    const auto isAActive = audioProcessor.isSnapshotAActive();
    const auto snapshotState = isAActive ? 0 : 1;

    if (snapshotState == shownSnapshotState)
        return;

    shownSnapshotState = snapshotState;
    snapshotAButton.setToggleState (isAActive, juce::dontSendNotification);
    snapshotBButton.setToggleState (! isAActive, juce::dontSendNotification);
}
