#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ids
{
    static const juce::String input = "input", output = "output", level = "level", tone = "tone",
                              opamp = "opamp", supply = "supply", maxGain = "maxgain", oversampling = "oversampling";
}

juce::AudioProcessorValueTreeState::ParameterLayout R7Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto db = AudioParameterFloatAttributes().withLabel ("dB");
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::input, 1 }, "Input", NormalisableRange<float> (-24.f, 24.f, 0.1f), 0.f, db));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::output, 1 }, "Output", NormalisableRange<float> (-36.f, 12.f, 0.1f), -12.f, db));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::level, 1 }, "Level", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.5f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::tone, 1 }, "Tone", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.5f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::opamp, 1 }, "Op-amp", StringArray { "TL072", "AD712" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::supply, 1 }, "Supply", NormalisableRange<float> (9.f, 36.f, 0.1f), 32.f,
                                                  AudioParameterFloatAttributes().withLabel ("V")));
    NormalisableRange<float> r7Range (2.2f, 47.f, 0.01f); r7Range.setSkewForCentre (10.f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::maxGain, 1 }, "Max Gain (R7)", r7Range, 10.f,
                                                  AudioParameterFloatAttributes().withLabel ("kOhm")));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::oversampling, 1 }, "Oversampling", StringArray { "2x", "4x", "8x" }, 1));
    return l;
}

R7Processor::R7Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "R7", createLayout())
{
    pInput = apvts.getRawParameterValue (ids::input);   pOutput = apvts.getRawParameterValue (ids::output);
    pLevel = apvts.getRawParameterValue (ids::level);   pTone = apvts.getRawParameterValue (ids::tone);
    pOpAmp = apvts.getRawParameterValue (ids::opamp);   pSupply = apvts.getRawParameterValue (ids::supply);
    pMaxGain = apvts.getRawParameterValue (ids::maxGain); pOversampling = apvts.getRawParameterValue (ids::oversampling);
}

bool R7Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void R7Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseRate = sampleRate;
    maxBlock = samplesPerBlock;
    for (int i = 0; i < 3; ++i)
    {
        oversamplers[(size_t) i] = std::make_unique<juce::dsp::Oversampling<float>> (
            maxChannels, (size_t) (i + 1), juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        oversamplers[(size_t) i]->initProcessing ((size_t) samplesPerBlock);
    }
    for (auto* s : { &level, &tone, &rail, &r7 }) s->reset (sampleRate, 0.05);
    inGain.reset (sampleRate, 0.05); outGain.reset (sampleRate, 0.05);
    level.setCurrentAndTargetValue (*pLevel); tone.setCurrentAndTargetValue (*pTone);
    rail.setCurrentAndTargetValue (*pSupply * 0.5); r7.setCurrentAndTargetValue (*pMaxGain * 1000.0);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pInput->load()));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
    osIndex = -1;
    configureOversampling ((int) pOversampling->load());
}

void R7Processor::configureOversampling (int index)
{
    if (index == osIndex) return;
    osIndex = index;
    auto& os = *oversamplers[(size_t) index];
    os.reset();
    const double rate = baseRate * (double) os.getOversamplingFactor();
    for (auto& c : circuits)
    {
        c.setParams (readCircuitParams (false, 0));
        c.prepare (rate);
    }
    setLatencySamples ((int) std::round (os.getLatencyInSamples()));
}

lowhell::R7Circuit::Params R7Processor::readCircuitParams (bool smoothed, int steps)
{
    lowhell::R7Circuit::Params p;
    if (smoothed)
    {
        p.level = level.skip (steps); p.tone = tone.skip (steps);
        p.railVolts = rail.skip (steps); p.r7 = r7.skip (steps);
    }
    else
    {
        p.level = pLevel->load(); p.tone = pTone->load();
        p.railVolts = pSupply->load() * 0.5; p.r7 = pMaxGain->load() * 1000.0;
    }
    p.opAmp = pOpAmp->load() > 0.5f ? lowhell::R7Circuit::OpAmp::AD712 : lowhell::R7Circuit::OpAmp::TL072;
    return p;
}

static void applySmoothedGain (juce::SmoothedValue<float>& gain, juce::AudioBuffer<float>& buffer, int numCh, int numSamples)
{
    // Every channel gets the same ramp: run a copy per channel, then advance the original.
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto g = gain;
        g.applyGain (buffer.getWritePointer (ch), numSamples);
    }
    gain.skip (numSamples);
}

void R7Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), maxChannels);
    const int numSamples = buffer.getNumSamples();
    for (int ch = numCh; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, numSamples);

    configureOversampling ((int) pOversampling->load());
    level.setTargetValue (*pLevel); tone.setTargetValue (*pTone);
    rail.setTargetValue (*pSupply * 0.5); r7.setTargetValue (*pMaxGain * 1000.0);
    inGain.setTargetValue (juce::Decibels::decibelsToGain (pInput->load()));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));

    // Input gain. 0 dBFS = 1 V peak at the pedal input.
    applySmoothedGain (inGain, buffer, numCh, numSamples);

    auto& os = *oversamplers[(size_t) osIndex];
    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) numCh, (size_t) numSamples);
    auto up = os.processSamplesUp (block);
    const int factor = (int) os.getOversamplingFactor();
    const int upSamples = (int) up.getNumSamples();

    for (int start = 0; start < upSamples; start += controlInterval * factor)
    {
        const int len = juce::jmin (controlInterval * factor, upSamples - start);
        const auto p = readCircuitParams (true, len / factor);
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& c = circuits[(size_t) ch];
            c.setParams (p);
            float* d = up.getChannelPointer ((size_t) ch) + start;
            for (int i = 0; i < len; ++i)
                d[i] = (float) c.processSample ((double) d[i]);
        }
    }

    os.processSamplesDown (block);
    applySmoothedGain (outGain, buffer, numCh, numSamples);
}

void R7Processor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void R7Processor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* R7Processor::createEditor() { return new R7Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new R7Processor(); }
