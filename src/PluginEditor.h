#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class R7LookAndFeel : public juce::LookAndFeel_V4
{
public:
    R7LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

class R7Editor : public juce::AudioProcessorEditor
{
public:
    explicit R7Editor (R7Processor&);
    ~R7Editor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& text, juce::Colour labelColour);
    void placeKnob (Knob&, juce::Rectangle<int> area);

    R7Processor& processor;
    R7LookAndFeel lnf;
    Knob input, output, level, tone, supply, maxGain;
    juce::ToggleButton opAmpSwitch;
    juce::Label opAmpLabel;
    juce::ComboBox oversampling;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> opAmpAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> osAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (R7Editor)
};
