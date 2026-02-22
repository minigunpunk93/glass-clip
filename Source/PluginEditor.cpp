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
constexpr float meterDecayPerTimerTick = 0.03f;

float gainToMeterNormalised (float gain) noexcept
{
    const auto safeGain = juce::jmax (gain, 1.0e-6f);
    const auto dB = juce::Decibels::gainToDecibels (safeGain, -60.0f);
    return juce::jlimit (0.0f, 1.0f, (dB + 60.0f) / 60.0f);
}
} // namespace

//==============================================================================
GlassclipAudioProcessorEditor::GlassclipAudioProcessorEditor (GlassclipAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setupKnob (driveSlider, driveLabel, "Drive");
    setupKnob (ceilingSlider, ceilingLabel, "Ceiling");
    setupKnob (mixSlider, mixLabel, "Mix");
    setupKnob (outputSlider, outputLabel, "Output");
    setupChoice (oversamplingBox, oversamplingLabel, "Oversampling");

    auto& apvts = audioProcessor.getAPVTS();
    if (auto* oversamplingParameter = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (GlassClipParameters::oversamplingId)))
    {
        for (int i = 0; i < oversamplingParameter->choices.size(); ++i)
            oversamplingBox.addItem (oversamplingParameter->choices[i], i + 1);
    }

    if (oversamplingBox.getNumItems() == 0)
        oversamplingBox.addItemList (juce::StringArray { "Off", "2x", "4x" }, 1);

    driveAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::driveId, driveSlider);
    ceilingAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::ceilingId, ceilingSlider);
    mixAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::mixId, mixSlider);
    outputAttachment = std::make_unique<SliderAttachment> (apvts, GlassClipParameters::outputId, outputSlider);
    oversamplingAttachment = std::make_unique<ComboBoxAttachment> (apvts, GlassClipParameters::oversamplingId, oversamplingBox);

    setSize (640, 250);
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
    g.drawText ("GlassClip", topBar.removeFromLeft (140), juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (13.0f));
    g.setColour (juce::Colours::silver);
    g.drawText ("Clip", clipLedBounds.translated (-42, 0), juce::Justification::centredRight);

    g.setColour (clipLedOn ? juce::Colour::fromRGB (255, 90, 70) : juce::Colour::fromRGB (70, 24, 24));
    g.fillEllipse (clipLedBounds.toFloat());
    g.setColour (juce::Colour::fromRGB (30, 30, 30));
    g.drawEllipse (clipLedBounds.toFloat(), 1.0f);

    auto drawMeterGroup = [&] (juce::Rectangle<int> bounds,
                               const std::array<float, 2>& levels,
                               const juce::String& title,
                               juce::Colour activeColour)
    {
        g.setColour (juce::Colours::silver);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (title, bounds.removeFromTop (16), juce::Justification::centredLeft);

        g.setColour (juce::Colour::fromRGB (28, 30, 34));
        g.fillRoundedRectangle (bounds.toFloat(), 3.0f);

        auto bars = bounds.reduced (4, 3);
        const auto gap = 6;
        const auto barWidth = (bars.getWidth() - gap) / 2;

        for (int channel = 0; channel < 2; ++channel)
        {
            auto channelBar = bars.removeFromLeft (barWidth);
            if (channel == 0)
                bars.removeFromLeft (gap);

            g.setColour (juce::Colour::fromRGB (40, 42, 48));
            g.fillRect (channelBar);

            const auto level = gainToMeterNormalised (levels[static_cast<size_t> (channel)]);
            const auto filledHeight = static_cast<int> (std::round (level * static_cast<float> (channelBar.getHeight())));
            auto fill = channelBar.withTop (channelBar.getBottom() - filledHeight);

            g.setColour (activeColour);
            g.fillRect (fill);
        }
    };

    drawMeterGroup (inputMeterBounds, displayedInputPeaks, "In", juce::Colour::fromRGB (110, 190, 255));
    drawMeterGroup (outputMeterBounds, displayedOutputPeaks, "Out", juce::Colour::fromRGB (255, 164, 102));
}

void GlassclipAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced (16);
    auto topRow = bounds.removeFromTop (34);

    auto topControls = topRow;
    topControls.removeFromLeft (160);
    oversamplingLabel.setBounds (topControls.removeFromLeft (95));
    oversamplingBox.setBounds (topControls.removeFromLeft (80));
    clipLedBounds = topControls.removeFromRight (16).withSizeKeepingCentre (12, 12);

    auto body = bounds.reduced (2);
    auto meters = body.removeFromRight (120);
    inputMeterBounds = meters.removeFromTop ((meters.getHeight() - 8) / 2);
    meters.removeFromTop (8);
    outputMeterBounds = meters;

    auto controls = body;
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

    bool meterChanged = false;
    for (int channel = 0; channel < 2; ++channel)
    {
        const auto inputTarget = audioProcessor.getInputPeak (channel);
        const auto outputTarget = audioProcessor.getOutputPeak (channel);

        auto& inputDisplay = displayedInputPeaks[static_cast<size_t> (channel)];
        auto& outputDisplay = displayedOutputPeaks[static_cast<size_t> (channel)];

        const auto nextInput = (inputTarget > inputDisplay)
                                 ? inputTarget
                                 : juce::jmax (0.0f, inputDisplay - meterDecayPerTimerTick);
        const auto nextOutput = (outputTarget > outputDisplay)
                                  ? outputTarget
                                  : juce::jmax (0.0f, outputDisplay - meterDecayPerTimerTick);

        meterChanged = meterChanged
                        || (std::abs (nextInput - inputDisplay) > 1.0e-4f)
                        || (std::abs (nextOutput - outputDisplay) > 1.0e-4f);

        inputDisplay = nextInput;
        outputDisplay = nextOutput;
    }

    const auto now = juce::Time::getMillisecondCounter();
    const auto shouldBeOn = now < clipLedHoldUntilMs;

    if (shouldBeOn != clipLedOn)
    {
        clipLedOn = shouldBeOn;
        repaint (clipLedBounds.expanded (2));
    }

    if (meterChanged)
        repaint (inputMeterBounds.getUnion (outputMeterBounds).expanded (2));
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

void GlassclipAudioProcessorEditor::setupChoice (juce::ComboBox& box, juce::Label& label, const juce::String& text)
{
    box.setJustificationType (juce::Justification::centred);
    box.setColour (juce::ComboBox::backgroundColourId, juce::Colour::fromRGB (22, 24, 28));
    box.setColour (juce::ComboBox::textColourId, juce::Colours::whitesmoke);
    box.setColour (juce::ComboBox::outlineColourId, juce::Colour::fromRGB (48, 49, 56));
    addAndMakeVisible (box);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centredLeft);
    label.setColour (juce::Label::textColourId, juce::Colours::gainsboro);
    addAndMakeVisible (label);
}
