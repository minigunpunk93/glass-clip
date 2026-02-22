#pragma once

#include <JuceHeader.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

class ClipperDSP
{
public:
    enum class OversamplingMode : int
    {
        off = 0,
        x2  = 1,
        x4  = 2
    };

    struct ParameterHandles
    {
        std::atomic<float>* driveDb = nullptr;
        std::atomic<float>* ceilingDb = nullptr;
        std::atomic<float>* mixPercent = nullptr;
        std::atomic<float>* outputDb = nullptr;
        std::atomic<float>* oversamplingMode = nullptr;
    };

    void setParameterHandles (ParameterHandles handles) noexcept;
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void process (juce::AudioBuffer<float>& buffer) noexcept;
    void reset() noexcept;

    OversamplingMode getRequestedOversamplingMode() const noexcept;
    int getLatencySamplesForMode (OversamplingMode mode) const noexcept;

    float getInputPeak (int channel) const noexcept;
    float getOutputPeak (int channel) const noexcept;

    bool readAndClearClipFlag() noexcept;

private:
    void initialiseOversamplers (int maxBlockSize, int numChannels);
    void applyModeChangeIfNeeded() noexcept;
    void updateDriveAndCeilingSmoothingRate (double sampleRate) noexcept;

    juce::dsp::Oversampling<float>* getOversamplerForMode (OversamplingMode mode) noexcept;
    const juce::dsp::Oversampling<float>* getOversamplerForMode (OversamplingMode mode) const noexcept;

    static OversamplingMode modeFromChoiceValue (float value) noexcept;
    static int getOversamplingFactor (OversamplingMode mode) noexcept;

    void processDriveAndClip (juce::dsp::AudioBlock<float>& block, bool& clipDetected) noexcept;
    void processDriveAndClipWithoutOversampling (juce::AudioBuffer<float>& buffer,
                                                 int numChannels,
                                                 int offset,
                                                 int blockSamples,
                                                 bool& clipDetected) noexcept;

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
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeSwitchRamp;

    juce::AudioBuffer<float> dryBuffer;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler2x;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler4x;

    std::atomic<bool> clipped { false };
    std::array<std::atomic<float>, 2> inputPeaks { std::atomic<float> { 0.0f }, std::atomic<float> { 0.0f } };
    std::array<std::atomic<float>, 2> outputPeaks { std::atomic<float> { 0.0f }, std::atomic<float> { 0.0f } };

    OversamplingMode activeOversamplingMode = OversamplingMode::off;

    double currentSampleRate = 44100.0;
    double driveCeilingSmoothingSampleRate = 0.0;
};
