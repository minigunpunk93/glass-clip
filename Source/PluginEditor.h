/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>

class GlassLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    GlassLookAndFeel();

    void drawRotarySlider (juce::Graphics& g,
                           int x,
                           int y,
                           int width,
                           int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool isMouseOverButton,
                               bool isButtonDown) override;

    void drawButtonText (juce::Graphics& g,
                         juce::TextButton& button,
                         bool isMouseOverButton,
                         bool isButtonDown) override;

    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
};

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
    void setupKnob (juce::Slider& slider, juce::Label& label, const juce::String& text, bool isHeroKnob = false);
    void setupSegmentButton (juce::TextButton& button, const juce::String& text, int index);
    void setupActionButton (juce::TextButton& button);

    void updateOversamplingButtonsFromParameter();
    void setOversamplingChoiceFromUI (int choiceIndex);
    void updateSnapshotButtons();

    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    GlassclipAudioProcessor& audioProcessor;
    GlassLookAndFeel glassLookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 400 };

    juce::Slider driveSlider;
    juce::Slider ceilingSlider;
    juce::Slider mixSlider;
    juce::Slider outputSlider;
    juce::TextButton oversamplingOffButton;
    juce::TextButton oversampling2xButton;
    juce::TextButton oversampling4xButton;
    juce::RangedAudioParameter* oversamplingParameter = nullptr;
    std::atomic<float>* oversamplingChoiceValue = nullptr;
    int shownOversamplingChoice = -1;

    juce::Label driveLabel;
    juce::Label ceilingLabel;
    juce::Label mixLabel;
    juce::Label outputLabel;
    juce::Label oversamplingLabel;
    juce::Label snapshotLabel;

    juce::TextButton snapshotAButton;
    juce::TextButton snapshotBButton;
    juce::TextButton copyAToBButton;
    juce::TextButton copyBToAButton;

    juce::TextButton qualityHelpButton;
    bool qualityOverlayVisible = false;

    std::unique_ptr<SliderAttachment> driveAttachment;
    std::unique_ptr<SliderAttachment> ceilingAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> outputAttachment;

    juce::Rectangle<int> panelBounds;
    juce::Rectangle<int> qualityOverlayBounds;
    juce::Rectangle<int> clipLedBounds;
    juce::Rectangle<int> inputMeterBounds;
    juce::Rectangle<int> outputMeterBounds;

    float clipLedIntensity = 0.0f;
    juce::uint32 clipLedHoldUntilMs = 0;

    std::array<float, 2> displayedInputPeaks { 0.0f, 0.0f };
    std::array<float, 2> displayedOutputPeaks { 0.0f, 0.0f };

    int shownSnapshotState = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlassclipAudioProcessorEditor)
};
