#include "ClipperDSP.h"

#include <cmath>

namespace
{
constexpr double smoothingTimeSeconds = 0.02;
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

    driveLinear.reset (currentSampleRate, smoothingTimeSeconds);
    ceilingLinear.reset (currentSampleRate, smoothingTimeSeconds);
    mix01.reset (currentSampleRate, smoothingTimeSeconds);
    outputLinear.reset (currentSampleRate, smoothingTimeSeconds);

    reset();
}

void ClipperDSP::reset() noexcept
{
    const auto drive = getDriveLinearTarget();
    const auto ceiling = getCeilingLinearTarget();
    const auto mix = getMixTarget();
    const auto output = getOutputLinearTarget();

    driveLinear.setCurrentAndTargetValue (drive);
    ceilingLinear.setCurrentAndTargetValue (ceiling);
    mix01.setCurrentAndTargetValue (mix);
    outputLinear.setCurrentAndTargetValue (output);
}

void ClipperDSP::process (juce::AudioBuffer<float>& buffer) noexcept
{
    const auto numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    const auto numChannels = juce::jmin (buffer.getNumChannels(), dryBuffer.getNumChannels());
    if (numChannels <= 0)
        return;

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

    for (int offset = 0; offset < numSamples; offset += scratchSamples)
    {
        const auto blockSamples = juce::jmin (scratchSamples, numSamples - offset);

        for (int channel = 0; channel < numChannels; ++channel)
            juce::FloatVectorOperations::copy (dryChannels[channel], wetChannels[channel] + offset, blockSamples);

        for (int sample = 0; sample < blockSamples; ++sample)
        {
            const auto drive = driveLinear.getNextValue();
            const auto ceiling = juce::jmax (minCeilingLinear, ceilingLinear.getNextValue());
            const auto mix = juce::jlimit (0.0f, 1.0f, mix01.getNextValue());
            const auto output = outputLinear.getNextValue();

            const auto lower = -ceiling;
            const auto upper = ceiling;

            for (int channel = 0; channel < numChannels; ++channel)
            {
                auto& inOut = wetChannels[channel][offset + sample];
                const auto dry = dryChannels[channel][sample];

                const auto driven = inOut * drive;
                if (std::abs (driven) > ceiling)
                    clipDetected = true;

                const auto wet = juce::jlimit (lower, upper, driven);
                const auto mixed = dry + ((wet - dry) * mix);
                inOut = mixed * output;
            }
        }
    }

    if (clipDetected)
        clipped.store (true, std::memory_order_release);
}

bool ClipperDSP::readAndClearClipFlag() noexcept
{
    return clipped.exchange (false, std::memory_order_acq_rel);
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
