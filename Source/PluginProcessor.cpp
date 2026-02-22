/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <array>

namespace
{
const juce::Identifier abSnapshotsStateId { "ABSnapshots" };
const juce::Identifier snapshotStateId { "Snapshot" };
const juce::Identifier snapshotSlotPropertyId { "slot" };
const juce::Identifier activeSnapshotPropertyId { "activeSlot" };

juce::String snapshotSlotToString (GlassclipAudioProcessor::SnapshotSlot slot)
{
    return slot == GlassclipAudioProcessor::SnapshotSlot::A ? "A" : "B";
}

constexpr std::array<const char*, 5> snapshotParameterIds
{
    GlassClipParameters::driveId,
    GlassClipParameters::ceilingId,
    GlassClipParameters::mixId,
    GlassClipParameters::outputId,
    GlassClipParameters::oversamplingId
};
} // namespace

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

    initialiseABSnapshots();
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
    storeCurrentParametersToActiveSnapshot();
    getOrCreateABSnapshotsState().setProperty (activeSnapshotPropertyId,
                                               static_cast<int> (activeSnapshotSlot),
                                               nullptr);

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
    initialiseABSnapshots();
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

void GlassclipAudioProcessor::switchToSnapshotA()
{
    switchToSnapshot (SnapshotSlot::A);
}

void GlassclipAudioProcessor::switchToSnapshotB()
{
    switchToSnapshot (SnapshotSlot::B);
}

void GlassclipAudioProcessor::copySnapshotAToB()
{
    copySnapshot (SnapshotSlot::A, SnapshotSlot::B);
}

void GlassclipAudioProcessor::copySnapshotBToA()
{
    copySnapshot (SnapshotSlot::B, SnapshotSlot::A);
}

bool GlassclipAudioProcessor::isSnapshotAActive() const noexcept
{
    return activeSnapshotSlot == SnapshotSlot::A;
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

GlassclipAudioProcessor::SnapshotSlot GlassclipAudioProcessor::snapshotSlotFromInt (int slotValue) noexcept
{
    return slotValue == static_cast<int> (SnapshotSlot::B) ? SnapshotSlot::B : SnapshotSlot::A;
}

void GlassclipAudioProcessor::initialiseABSnapshots()
{
    auto snapshotsState = getOrCreateABSnapshotsState();

    auto snapshotA = getOrCreateSnapshotNode (SnapshotSlot::A);
    auto snapshotB = getOrCreateSnapshotNode (SnapshotSlot::B);

    if (snapshotA.getNumProperties() <= 1)
        storeCurrentParametersToSnapshotNode (snapshotA);

    if (snapshotB.getNumProperties() <= 1)
        storeCurrentParametersToSnapshotNode (snapshotB);

    activeSnapshotSlot = snapshotSlotFromInt (static_cast<int> (
        snapshotsState.getProperty (activeSnapshotPropertyId, static_cast<int> (SnapshotSlot::A))));
}

void GlassclipAudioProcessor::switchToSnapshot (SnapshotSlot targetSlot)
{
    if (targetSlot == activeSnapshotSlot)
        return;

    auto snapshotsState = getOrCreateABSnapshotsState();
    auto currentSnapshot = getOrCreateSnapshotNode (activeSnapshotSlot);
    storeCurrentParametersToSnapshotNode (currentSnapshot);

    auto targetSnapshot = getOrCreateSnapshotNode (targetSlot);
    applySnapshotNodeToParameters (targetSnapshot);

    activeSnapshotSlot = targetSlot;
    snapshotsState.setProperty (activeSnapshotPropertyId, static_cast<int> (targetSlot), nullptr);
}

void GlassclipAudioProcessor::copySnapshot (SnapshotSlot sourceSlot, SnapshotSlot targetSlot)
{
    auto sourceNode = getOrCreateSnapshotNode (sourceSlot);
    auto targetNode = getOrCreateSnapshotNode (targetSlot);

    if (sourceSlot == activeSnapshotSlot)
        storeCurrentParametersToSnapshotNode (sourceNode);

    for (const auto* parameterId : snapshotParameterIds)
        targetNode.setProperty (parameterId, sourceNode.getProperty (parameterId), nullptr);

    if (targetSlot == activeSnapshotSlot)
        applySnapshotNodeToParameters (targetNode);
}

juce::ValueTree GlassclipAudioProcessor::getOrCreateABSnapshotsState()
{
    auto snapshotsState = parameters.state.getChildWithName (abSnapshotsStateId);
    if (! snapshotsState.isValid())
    {
        snapshotsState = juce::ValueTree (abSnapshotsStateId);
        parameters.state.appendChild (snapshotsState, nullptr);
    }

    if (! snapshotsState.hasProperty (activeSnapshotPropertyId))
    {
        snapshotsState.setProperty (activeSnapshotPropertyId,
                                    static_cast<int> (SnapshotSlot::A),
                                    nullptr);
    }

    return snapshotsState;
}

juce::ValueTree GlassclipAudioProcessor::getOrCreateSnapshotNode (SnapshotSlot slot)
{
    auto snapshotsState = getOrCreateABSnapshotsState();
    const auto slotAsString = snapshotSlotToString (slot);

    for (int i = 0; i < snapshotsState.getNumChildren(); ++i)
    {
        auto child = snapshotsState.getChild (i);
        if (child.hasType (snapshotStateId) && child.getProperty (snapshotSlotPropertyId).toString() == slotAsString)
            return child;
    }

    auto newSnapshot = juce::ValueTree (snapshotStateId);
    newSnapshot.setProperty (snapshotSlotPropertyId, slotAsString, nullptr);
    snapshotsState.appendChild (newSnapshot, nullptr);
    return newSnapshot;
}

void GlassclipAudioProcessor::storeCurrentParametersToSnapshotNode (juce::ValueTree snapshotNode)
{
    if (! snapshotNode.isValid())
        return;

    for (const auto* parameterId : snapshotParameterIds)
        snapshotNode.setProperty (parameterId, getCurrentParameterPlainValue (parameterId), nullptr);
}

void GlassclipAudioProcessor::storeCurrentParametersToActiveSnapshot()
{
    auto activeSnapshotNode = getOrCreateSnapshotNode (activeSnapshotSlot);
    storeCurrentParametersToSnapshotNode (activeSnapshotNode);
}

void GlassclipAudioProcessor::applySnapshotNodeToParameters (const juce::ValueTree& snapshotNode)
{
    if (! snapshotNode.isValid())
        return;

    for (const auto* parameterId : snapshotParameterIds)
    {
        if (! snapshotNode.hasProperty (parameterId))
            continue;

        const auto value = static_cast<float> (snapshotNode.getProperty (parameterId));
        setParameterValueById (parameterId, value);
    }
}

void GlassclipAudioProcessor::setParameterValueById (const juce::String& parameterId, float plainValue)
{
    if (auto* parameter = parameters.getParameter (parameterId))
    {
        const auto normalised = parameter->convertTo0to1 (plainValue);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (normalised);
        parameter->endChangeGesture();
    }
}

float GlassclipAudioProcessor::getCurrentParameterPlainValue (const juce::String& parameterId) const
{
    if (auto* parameter = parameters.getParameter (parameterId))
        return parameter->convertFrom0to1 (parameter->getValue());

    return 0.0f;
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GlassclipAudioProcessor();
}
