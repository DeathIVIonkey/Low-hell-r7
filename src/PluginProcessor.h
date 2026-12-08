#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "R7Circuit.h"

class R7Processor : public juce::AudioProcessor
{
public:
    R7Processor();
    ~R7Processor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "R-7"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void configureOversampling (int index);
    lowhell::R7Circuit::Params readCircuitParams (bool smoothed, int steps);

    static constexpr int maxChannels = 2;
    static constexpr int controlInterval = 32; // base-rate samples between circuit updates

    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> oversamplers; // 2x, 4x, 8x
    int osIndex = -1;
    std::array<lowhell::R7Circuit, maxChannels> circuits;

    juce::SmoothedValue<double> level, tone, rail, r7;
    juce::SmoothedValue<float> inGain, outGain;

    std::atomic<float>* pInput = nullptr; std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pLevel = nullptr; std::atomic<float>* pTone = nullptr;
    std::atomic<float>* pOpAmp = nullptr; std::atomic<float>* pSupply = nullptr;
    std::atomic<float>* pMaxGain = nullptr; std::atomic<float>* pOversampling = nullptr;

    double baseRate = 48000.0;
    int maxBlock = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (R7Processor)
};
