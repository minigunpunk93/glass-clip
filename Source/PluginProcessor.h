/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ClipperDSP.h"

namespace GlassClipParameters
{
inline constexpr auto driveId = "drive";
inline constexpr auto ceilingId = "ceiling";
inline constexpr auto mixId = "mix";
inline constexpr auto outputId = "output";
inline constexpr auto oversamplingId = "oversampling";
} // namespace GlassClipParameters

//==============================================================================
/**
*/
class GlassclipAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    GlassclipAudioProcessor();
    ~GlassclipAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept;
    bool consumeClipFlag() noexcept;
    float getInputPeak (int channel) const noexcept;
    float getOutputPeak (int channel) const noexcept;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState parameters;
    ClipperDSP clipperDSP;
    int activeOversamplingChoice = 0;
    int activeLatencySamples = 0;

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlassclipAudioProcessor)
};
