#pragma once

#include <JuceHeader.h>
#include <atomic>

class ClipperDSP
{
public:
    struct ParameterHandles
    {
        std::atomic<float>* driveDb = nullptr;
        std::atomic<float>* ceilingDb = nullptr;
        std::atomic<float>* mixPercent = nullptr;
        std::atomic<float>* outputDb = nullptr;
    };

    void setParameterHandles (ParameterHandles handles) noexcept;
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void process (juce::AudioBuffer<float>& buffer) noexcept;
    void reset() noexcept;

    bool readAndClearClipFlag() noexcept;

private:
    float getDriveLinearTarget() const noexcept;
    float getCeilingLinearTarget() const noexcept;
    float getMixTarget() const noexcept;
    float getOutputLinearTarget() const noexcept;

    static float loadParamOrDefault (const std::atomic<float>* value, float fallback) noexcept;

    ParameterHandles parameterHandles {};

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> driveLinear;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ceilingLinear;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mix01;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputLinear;

    juce::AudioBuffer<float> dryBuffer;
    std::atomic<bool> clipped { false };

    double currentSampleRate = 44100.0;
};
