/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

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

    void timerCallback() override;
    void setupKnob (juce::Slider& slider, juce::Label& label, const juce::String& text);

    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    GlassclipAudioProcessor& audioProcessor;

    juce::Slider driveSlider;
    juce::Slider ceilingSlider;
    juce::Slider mixSlider;
    juce::Slider outputSlider;

    juce::Label driveLabel;
    juce::Label ceilingLabel;
    juce::Label mixLabel;
    juce::Label outputLabel;

    std::unique_ptr<SliderAttachment> driveAttachment;
    std::unique_ptr<SliderAttachment> ceilingAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> outputAttachment;

    juce::Rectangle<int> clipLedBounds;
    bool clipLedOn = false;
    juce::uint32 clipLedHoldUntilMs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlassclipAudioProcessorEditor)
};
