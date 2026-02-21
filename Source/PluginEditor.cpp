/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int clipLedLatchMs = 300;
} // namespace

//==============================================================================
GlassclipAudioProcessorEditor::GlassclipAudioProcessorEditor (GlassclipAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setupKnob (driveSlider, driveLabel, "Drive");
    setupKnob (ceilingSlider, ceilingLabel, "Ceiling");
    setupKnob (mixSlider, mixLabel, "Mix");
    setupKnob (outputSlider, outputLabel, "Output");

    auto& apvts = audioProcessor.getAPVTS();
    driveAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::driveId, driveSlider);
    ceilingAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::ceilingId, ceilingSlider);
    mixAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::mixId, mixSlider);
    outputAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::outputId, outputSlider);

    setSize (520, 220);
    startTimerHz (30);
}

GlassclipAudioProcessorEditor::~GlassclipAudioProcessorEditor()
{
    stopTimer();
}

//==============================================================================
void GlassclipAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour::fromRGB (16, 17, 19));

    auto topBar = getLocalBounds().removeFromTop (40).reduced (16, 8);
    g.setColour (juce::Colours::whitesmoke);
    g.setFont (juce::FontOptions (18.0f));
    g.drawText ("GlassClip", topBar.removeFromLeft (160), juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (13.0f));
    g.setColour (juce::Colours::silver);
    g.drawText ("Clip", clipLedBounds.translated (-42, 0), juce::Justification::centredRight);

    g.setColour (clipLedOn ? juce::Colour::fromRGB (255, 90, 70) : juce::Colour::fromRGB (70, 24, 24));
    g.fillEllipse (clipLedBounds.toFloat());
    g.setColour (juce::Colour::fromRGB (30, 30, 30));
    g.drawEllipse (clipLedBounds.toFloat(), 1.0f);
}

void GlassclipAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced (16);
    auto topRow = bounds.removeFromTop (32);
    clipLedBounds = topRow.removeFromRight (16).withSizeKeepingCentre (12, 12);

    auto controls = bounds.reduced (2);
    const auto gap = 10;
    const auto controlWidth = (controls.getWidth() - (gap * 3)) / 4;

    auto layoutControl = [] (juce::Rectangle<int> area, juce::Slider& slider, juce::Label& label)
    {
        label.setBounds (area.removeFromTop (18));
        slider.setBounds (area.reduced (2));
    };

    auto driveArea = controls.removeFromLeft (controlWidth);
    layoutControl (driveArea, driveSlider, driveLabel);
    controls.removeFromLeft (gap);

    auto ceilingArea = controls.removeFromLeft (controlWidth);
    layoutControl (ceilingArea, ceilingSlider, ceilingLabel);
    controls.removeFromLeft (gap);

    auto mixArea = controls.removeFromLeft (controlWidth);
    layoutControl (mixArea, mixSlider, mixLabel);
    controls.removeFromLeft (gap);

    layoutControl (controls, outputSlider, outputLabel);
}

void GlassclipAudioProcessorEditor::timerCallback()
{
    if (audioProcessor.consumeClipFlag())
        clipLedHoldUntilMs = juce::Time::getMillisecondCounter() + clipLedLatchMs;

    const auto now = juce::Time::getMillisecondCounter();
    const auto shouldBeOn = now < clipLedHoldUntilMs;

    if (shouldBeOn != clipLedOn)
    {
        clipLedOn = shouldBeOn;
        repaint (clipLedBounds.expanded (2));
    }
}

void GlassclipAudioProcessorEditor::setupKnob (juce::Slider& slider, juce::Label& label, const juce::String& text)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 20);
    slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour::fromRGB (255, 145, 90));
    slider.setColour (juce::Slider::thumbColourId, juce::Colour::fromRGB (255, 196, 160));
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::whitesmoke);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour::fromRGB (48, 49, 56));
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour::fromRGB (22, 24, 28));
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, juce::Colours::gainsboro);
    addAndMakeVisible (label);
}
