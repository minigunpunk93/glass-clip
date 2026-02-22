/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
GlassclipAudioProcessor::GlassclipAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       )
    , parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
#else
    : parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
#endif
{
    clipperDSP.setParameterHandles ({
        parameters.getRawParameterValue (GlassClipParameters::driveId),
        parameters.getRawParameterValue (GlassClipParameters::ceilingId),
        parameters.getRawParameterValue (GlassClipParameters::mixId),
        parameters.getRawParameterValue (GlassClipParameters::outputId),
        parameters.getRawParameterValue (GlassClipParameters::oversamplingId)
    });
}

GlassclipAudioProcessor::~GlassclipAudioProcessor()
{
}

//==============================================================================
const juce::String GlassclipAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool GlassclipAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool GlassclipAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool GlassclipAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double GlassclipAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int GlassclipAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
                // so this should be at least 1, even if you're not really implementing programs.
}

int GlassclipAudioProcessor::getCurrentProgram()
{
    return 0;
}

void GlassclipAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String GlassclipAudioProcessor::getProgramName (int index)
{
    return {};
}

void GlassclipAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
void GlassclipAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numChannels = juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels());
    clipperDSP.prepare (sampleRate, samplesPerBlock, numChannels);

    const auto mode = clipperDSP.getRequestedOversamplingMode();
    activeOversamplingChoice = static_cast<int> (mode);
    activeLatencySamples = clipperDSP.getLatencySamplesForMode (mode);
    setLatencySamples (activeLatencySamples);
}

void GlassclipAudioProcessor::releaseResources()
{
    clipperDSP.reset();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool GlassclipAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    // Some plugin hosts, such as certain GarageBand versions, will only
    // load plugins that support stereo bus layouts.
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    // This checks if the input layout matches the output layout
   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void GlassclipAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midiMessages);

    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    const auto requestedMode = clipperDSP.getRequestedOversamplingMode();
    const auto requestedChoice = static_cast<int> (requestedMode);
    if (requestedChoice != activeOversamplingChoice)
    {
        const auto requestedLatency = clipperDSP.getLatencySamplesForMode (requestedMode);

        if (requestedLatency != activeLatencySamples)
        {
            setLatencySamples (requestedLatency);
            activeLatencySamples = requestedLatency;
        }

        activeOversamplingChoice = requestedChoice;
    }

    clipperDSP.process (buffer);
}

//==============================================================================
bool GlassclipAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* GlassclipAudioProcessor::createEditor()
{
    return new GlassclipAudioProcessorEditor (*this);
}

//==============================================================================
void GlassclipAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void GlassclipAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState == nullptr)
        return;

    const auto newState = juce::ValueTree::fromXml (*xmlState);
    if (! newState.isValid() || newState.getType() != parameters.state.getType())
        return;

    parameters.replaceState (newState);
    clipperDSP.reset();

    const auto mode = clipperDSP.getRequestedOversamplingMode();
    activeOversamplingChoice = static_cast<int> (mode);
    activeLatencySamples = clipperDSP.getLatencySamplesForMode (mode);
    setLatencySamples (activeLatencySamples);
}

juce::AudioProcessorValueTreeState& GlassclipAudioProcessor::getAPVTS() noexcept
{
    return parameters;
}

bool GlassclipAudioProcessor::consumeClipFlag() noexcept
{
    return clipperDSP.readAndClearClipFlag();
}

float GlassclipAudioProcessor::getInputPeak (int channel) const noexcept
{
    return clipperDSP.getInputPeak (channel);
}

float GlassclipAudioProcessor::getOutputPeak (int channel) const noexcept
{
    return clipperDSP.getOutputPeak (channel);
}

juce::AudioProcessorValueTreeState::ParameterLayout GlassclipAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.reserve (5);

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        GlassClipParameters::driveId,
        "Drive",
        juce::NormalisableRange<float> (0.0f, 24.0f, 0.01f),
        0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        GlassClipParameters::ceilingId,
        "Ceiling",
        juce::NormalisableRange<float> (-12.0f, 0.0f, 0.01f),
        -0.1f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        GlassClipParameters::mixId,
        "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        100.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        GlassClipParameters::outputId,
        "Output",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.01f),
        0.0f));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        GlassClipParameters::oversamplingId,
        "Oversampling",
        juce::StringArray { "Off", "2x", "4x" },
        0));

    return { params.begin(), params.end() };
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GlassclipAudioProcessor();
}
