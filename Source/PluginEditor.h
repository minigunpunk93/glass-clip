/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>

//==============================================================================
/**
*/
class GlassclipAudioProcessorEditor  : public juce::AudioProcessorEditor
                                      , private juce::Timer
{
public:
    GlassclipAudioProcessorEditor (GlassclipAudioProcessor&);
    ~GlassclipAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    void timerCallback() override;
    void setupKnob (juce::Slider& slider, juce::Label& label, const juce::String& text);
    void setupChoice (juce::ComboBox& box, juce::Label& label, const juce::String& text);

    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    GlassclipAudioProcessor& audioProcessor;

    juce::Slider driveSlider;
    juce::Slider ceilingSlider;
    juce::Slider mixSlider;
    juce::Slider outputSlider;
    juce::ComboBox oversamplingBox;

    juce::Label driveLabel;
    juce::Label ceilingLabel;
    juce::Label mixLabel;
    juce::Label outputLabel;
    juce::Label oversamplingLabel;

    std::unique_ptr<SliderAttachment> driveAttachment;
    std::unique_ptr<SliderAttachment> ceilingAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> outputAttachment;
    std::unique_ptr<ComboBoxAttachment> oversamplingAttachment;

    juce::Rectangle<int> clipLedBounds;
    juce::Rectangle<int> inputMeterBounds;
    juce::Rectangle<int> outputMeterBounds;
    bool clipLedOn = false;
    juce::uint32 clipLedHoldUntilMs = 0;
    std::array<float, 2> displayedInputPeaks { 0.0f, 0.0f };
    std::array<float, 2> displayedOutputPeaks { 0.0f, 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlassclipAudioProcessorEditor)
};
