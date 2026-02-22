#include "ClipperDSP.h"

#include <cmath>

namespace
{
constexpr double smoothingTimeSeconds = 0.02;
constexpr double modeSwitchRampSeconds = 0.005;
constexpr float minCeilingLinear = 1.0e-5f;
} // namespace

void ClipperDSP::setParameterHandles (ParameterHandles handles) noexcept
{
    parameterHandles = handles;
}

void ClipperDSP::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    currentSampleRate = juce::jmax (1.0, sampleRate);

    const auto safeBlockSize = juce::jmax (1, maxBlockSize);
    const auto safeNumChannels = juce::jmax (1, numChannels);

    dryBuffer.setSize (safeNumChannels, safeBlockSize, false, false, true);
    initialiseOversamplers (safeBlockSize, safeNumChannels);

    mix01.reset (currentSampleRate, smoothingTimeSeconds);
    outputLinear.reset (currentSampleRate, smoothingTimeSeconds);
    modeSwitchRamp.reset (currentSampleRate, modeSwitchRampSeconds);

    activeOversamplingMode = getRequestedOversamplingMode();
    updateDriveAndCeilingSmoothingRate (currentSampleRate
                                        * static_cast<double> (getOversamplingFactor (activeOversamplingMode)));

    reset();
}

void ClipperDSP::reset() noexcept
{
    activeOversamplingMode = getRequestedOversamplingMode();
    updateDriveAndCeilingSmoothingRate (currentSampleRate
                                        * static_cast<double> (getOversamplingFactor (activeOversamplingMode)));

    const auto drive = getDriveLinearTarget();
    const auto ceiling = getCeilingLinearTarget();
    const auto mix = getMixTarget();
    const auto output = getOutputLinearTarget();

    driveLinear.setCurrentAndTargetValue (drive);
    ceilingLinear.setCurrentAndTargetValue (ceiling);
    mix01.setCurrentAndTargetValue (mix);
    outputLinear.setCurrentAndTargetValue (output);
    modeSwitchRamp.setCurrentAndTargetValue (1.0f);

    if (oversampler2x != nullptr)
        oversampler2x->reset();

    if (oversampler4x != nullptr)
        oversampler4x->reset();

    for (auto& value : inputPeaks)
        value.store (0.0f, std::memory_order_relaxed);

    for (auto& value : outputPeaks)
        value.store (0.0f, std::memory_order_relaxed);
}

void ClipperDSP::process (juce::AudioBuffer<float>& buffer) noexcept
{
    const auto numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    const auto numChannels = juce::jmin (buffer.getNumChannels(), dryBuffer.getNumChannels());
    if (numChannels <= 0)
        return;

    applyModeChangeIfNeeded();

    driveLinear.setTargetValue (getDriveLinearTarget());
    ceilingLinear.setTargetValue (getCeilingLinearTarget());
    mix01.setTargetValue (getMixTarget());
    outputLinear.setTargetValue (getOutputLinearTarget());

    auto* const* wetChannels = buffer.getArrayOfWritePointers();
    auto* const* dryChannels = dryBuffer.getArrayOfWritePointers();

    const auto scratchSamples = dryBuffer.getNumSamples();
    if (scratchSamples <= 0)
        return;

    bool clipDetected = false;
    std::array<float, 2> blockInputPeaks { 0.0f, 0.0f };
    std::array<float, 2> blockOutputPeaks { 0.0f, 0.0f };

    auto* oversampler = getOversamplerForMode (activeOversamplingMode);

    for (int offset = 0; offset < numSamples; offset += scratchSamples)
    {
        const auto blockSamples = juce::jmin (scratchSamples, numSamples - offset);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto* source = wetChannels[channel] + offset;
            auto* dryDestination = dryChannels[channel];

            float inputPeak = (channel < 2) ? blockInputPeaks[static_cast<size_t> (channel)] : 0.0f;

            for (int sample = 0; sample < blockSamples; ++sample)
            {
                const auto value = source[sample];
                dryDestination[sample] = value;
                inputPeak = juce::jmax (inputPeak, std::abs (value));
            }

            if (channel < 2)
                blockInputPeaks[static_cast<size_t> (channel)] = inputPeak;
        }

        if (oversampler != nullptr)
        {
            juce::dsp::AudioBlock<float> wetBlock (buffer);
            auto wetSubBlock = wetBlock.getSubBlock (static_cast<size_t> (offset),
                                                     static_cast<size_t> (blockSamples));
            const juce::dsp::AudioBlock<const float> wetSubBlockConst (wetSubBlock);
            auto upsampled = oversampler->processSamplesUp (wetSubBlockConst);
            processDriveAndClip (upsampled, clipDetected);
            oversampler->processSamplesDown (wetSubBlock);
        }
        else
        {
            processDriveAndClipWithoutOversampling (buffer, numChannels, offset, blockSamples, clipDetected);
        }

        for (int sample = 0; sample < blockSamples; ++sample)
        {
            const auto mix = juce::jlimit (0.0f, 1.0f, mix01.getNextValue());
            const auto output = outputLinear.getNextValue();
            const auto modeRamp = modeSwitchRamp.getNextValue();

            for (int channel = 0; channel < numChannels; ++channel)
            {
                auto& inOut = wetChannels[channel][offset + sample];
                const auto dry = dryChannels[channel][sample];
                const auto mixed = dry + ((inOut - dry) * mix);
                const auto processed = mixed * output * modeRamp;
                inOut = processed;

                if (channel < 2)
                {
                    auto& outputPeak = blockOutputPeaks[static_cast<size_t> (channel)];
                    outputPeak = juce::jmax (outputPeak, std::abs (processed));
                }
            }
        }
    }

    if (clipDetected)
        clipped.store (true, std::memory_order_release);

    inputPeaks[0].store (blockInputPeaks[0], std::memory_order_relaxed);
    inputPeaks[1].store (numChannels > 1 ? blockInputPeaks[1] : 0.0f, std::memory_order_relaxed);
    outputPeaks[0].store (blockOutputPeaks[0], std::memory_order_relaxed);
    outputPeaks[1].store (numChannels > 1 ? blockOutputPeaks[1] : 0.0f, std::memory_order_relaxed);
}

ClipperDSP::OversamplingMode ClipperDSP::getRequestedOversamplingMode() const noexcept
{
    return modeFromChoiceValue (loadParamOrDefault (parameterHandles.oversamplingMode, 0.0f));
}

int ClipperDSP::getLatencySamplesForMode (OversamplingMode mode) const noexcept
{
    if (mode == OversamplingMode::off)
        return 0;

    const auto* oversampler = getOversamplerForMode (mode);
    if (oversampler == nullptr)
        return 0;

    return static_cast<int> (std::lround (oversampler->getLatencyInSamples()));
}

float ClipperDSP::getInputPeak (int channel) const noexcept
{
    if (channel < 0 || channel >= static_cast<int> (inputPeaks.size()))
        return 0.0f;

    return inputPeaks[static_cast<size_t> (channel)].load (std::memory_order_relaxed);
}

float ClipperDSP::getOutputPeak (int channel) const noexcept
{
    if (channel < 0 || channel >= static_cast<int> (outputPeaks.size()))
        return 0.0f;

    return outputPeaks[static_cast<size_t> (channel)].load (std::memory_order_relaxed);
}

bool ClipperDSP::readAndClearClipFlag() noexcept
{
    return clipped.exchange (false, std::memory_order_acq_rel);
}

void ClipperDSP::initialiseOversamplers (int maxBlockSize, int numChannels)
{
    using FilterType = juce::dsp::Oversampling<float>::FilterType;

    const auto safeChannels = static_cast<size_t> (juce::jmax (1, numChannels));
    const auto safeBlockSize = static_cast<size_t> (juce::jmax (1, maxBlockSize));

    oversampler2x = std::make_unique<juce::dsp::Oversampling<float>> (safeChannels,
                                                                       1,
                                                                       FilterType::filterHalfBandPolyphaseIIR,
                                                                       true,
                                                                       true);
    oversampler4x = std::make_unique<juce::dsp::Oversampling<float>> (safeChannels,
                                                                       2,
                                                                       FilterType::filterHalfBandPolyphaseIIR,
                                                                       true,
                                                                       true);

    oversampler2x->initProcessing (safeBlockSize);
    oversampler4x->initProcessing (safeBlockSize);
    oversampler2x->reset();
    oversampler4x->reset();
}

void ClipperDSP::applyModeChangeIfNeeded() noexcept
{
    const auto requestedMode = getRequestedOversamplingMode();
    if (requestedMode == activeOversamplingMode)
        return;

    activeOversamplingMode = requestedMode;
    updateDriveAndCeilingSmoothingRate (currentSampleRate
                                        * static_cast<double> (getOversamplingFactor (activeOversamplingMode)));

    if (auto* oversampler = getOversamplerForMode (activeOversamplingMode))
        oversampler->reset();

    modeSwitchRamp.reset (currentSampleRate, modeSwitchRampSeconds);
    modeSwitchRamp.setCurrentAndTargetValue (0.0f);
    modeSwitchRamp.setTargetValue (1.0f);
}

void ClipperDSP::updateDriveAndCeilingSmoothingRate (double sampleRate) noexcept
{
    const auto safeSampleRate = juce::jmax (1.0, sampleRate);
    if (std::abs (safeSampleRate - driveCeilingSmoothingSampleRate) < 0.001)
        return;

    const auto driveCurrent = driveLinear.getCurrentValue();
    const auto driveTarget = driveLinear.getTargetValue();
    driveLinear.reset (safeSampleRate, smoothingTimeSeconds);
    driveLinear.setCurrentAndTargetValue (driveCurrent);
    driveLinear.setTargetValue (driveTarget);

    const auto ceilingCurrent = ceilingLinear.getCurrentValue();
    const auto ceilingTarget = ceilingLinear.getTargetValue();
    ceilingLinear.reset (safeSampleRate, smoothingTimeSeconds);
    ceilingLinear.setCurrentAndTargetValue (ceilingCurrent);
    ceilingLinear.setTargetValue (ceilingTarget);

    driveCeilingSmoothingSampleRate = safeSampleRate;
}

juce::dsp::Oversampling<float>* ClipperDSP::getOversamplerForMode (OversamplingMode mode) noexcept
{
    switch (mode)
    {
        case OversamplingMode::x2: return oversampler2x.get();
        case OversamplingMode::x4: return oversampler4x.get();
        case OversamplingMode::off: break;
    }

    return nullptr;
}

const juce::dsp::Oversampling<float>* ClipperDSP::getOversamplerForMode (OversamplingMode mode) const noexcept
{
    switch (mode)
    {
        case OversamplingMode::x2: return oversampler2x.get();
        case OversamplingMode::x4: return oversampler4x.get();
        case OversamplingMode::off: break;
    }

    return nullptr;
}

ClipperDSP::OversamplingMode ClipperDSP::modeFromChoiceValue (float value) noexcept
{
    const auto index = juce::jlimit (0, 2, static_cast<int> (std::lround (value)));

    switch (index)
    {
        case 1: return OversamplingMode::x2;
        case 2: return OversamplingMode::x4;
        case 0:
        default: return OversamplingMode::off;
    }
}

int ClipperDSP::getOversamplingFactor (OversamplingMode mode) noexcept
{
    switch (mode)
    {
        case OversamplingMode::x2: return 2;
        case OversamplingMode::x4: return 4;
        case OversamplingMode::off: break;
    }

    return 1;
}

void ClipperDSP::processDriveAndClip (juce::dsp::AudioBlock<float>& block, bool& clipDetected) noexcept
{
    const auto numChannels = static_cast<int> (block.getNumChannels());
    const auto numSamples = static_cast<int> (block.getNumSamples());

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const auto drive = driveLinear.getNextValue();
        const auto ceiling = juce::jmax (minCeilingLinear, ceilingLinear.getNextValue());
        const auto lower = -ceiling;
        const auto upper = ceiling;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto* channelData = block.getChannelPointer (static_cast<size_t> (channel));
            const auto driven = channelData[sample] * drive;

            if (std::abs (driven) > ceiling)
                clipDetected = true;

            channelData[sample] = juce::jlimit (lower, upper, driven);
        }
    }
}

void ClipperDSP::processDriveAndClipWithoutOversampling (juce::AudioBuffer<float>& buffer,
                                                         int numChannels,
                                                         int offset,
                                                         int blockSamples,
                                                         bool& clipDetected) noexcept
{
    auto* const* wetChannels = buffer.getArrayOfWritePointers();

    for (int sample = 0; sample < blockSamples; ++sample)
    {
        const auto drive = driveLinear.getNextValue();
        const auto ceiling = juce::jmax (minCeilingLinear, ceilingLinear.getNextValue());
        const auto lower = -ceiling;
        const auto upper = ceiling;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto& value = wetChannels[channel][offset + sample];
            const auto driven = value * drive;

            if (std::abs (driven) > ceiling)
                clipDetected = true;

            value = juce::jlimit (lower, upper, driven);
        }
    }
}

float ClipperDSP::getDriveLinearTarget() const noexcept
{
    return juce::Decibels::decibelsToGain (loadParamOrDefault (parameterHandles.driveDb, 0.0f));
}

float ClipperDSP::getCeilingLinearTarget() const noexcept
{
    return juce::jmax (minCeilingLinear,
                       juce::Decibels::decibelsToGain (loadParamOrDefault (parameterHandles.ceilingDb, -0.1f)));
}

float ClipperDSP::getMixTarget() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, loadParamOrDefault (parameterHandles.mixPercent, 100.0f) * 0.01f);
}

float ClipperDSP::getOutputLinearTarget() const noexcept
{
    return juce::Decibels::decibelsToGain (loadParamOrDefault (parameterHandles.outputDb, 0.0f));
}

float ClipperDSP::loadParamOrDefault (const std::atomic<float>* value, float fallback) noexcept
{
    if (value == nullptr)
        return fallback;

    return value->load (std::memory_order_relaxed);
}
