#include "PluginEditor.h"

namespace colours
{
    const juce::Colour bar { 0xff0b0b0b }, face { 0xff6e1414 }, faceDark { 0xff4a0c0c },
                       cream { 0xffefe6d2 }, knob { 0xff151515 }, accent { 0xffe0b04a };
}
constexpr int barHeight = 120;

R7LookAndFeel::R7LookAndFeel()
{
    setColour (juce::Label::textColourId, colours::cream);
    setColour (juce::ComboBox::backgroundColourId, colours::bar);
    setColour (juce::ComboBox::textColourId, colours::cream);
    setColour (juce::ComboBox::outlineColourId, colours::cream.withAlpha (0.3f));
    setColour (juce::PopupMenu::backgroundColourId, colours::bar);
}

void R7LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.f);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);

    // value arc
    juce::Path track, value;
    track.addCentredArc (c.x, c.y, r, r, 0.f, start, end, true);
    value.addCentredArc (c.x, c.y, r, r, 0.f, start, angle, true);
    g.setColour (colours::cream.withAlpha (0.18f));
    g.strokePath (track, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (colours::accent);
    g.strokePath (value, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // knob body
    const float kr = r * 0.78f;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - kr + 2.f, c.y - kr + 3.f, kr * 2.f, kr * 2.f);
    g.setGradientFill (juce::ColourGradient (colours::knob.brighter (0.35f), c.x, c.y - kr, colours::knob, c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.f, kr * 2.f);

    // pointer
    juce::Path p;
    p.addRoundedRectangle (-1.5f, -kr * 0.92f, 3.f, kr * 0.5f, 1.5f);
    g.setColour (colours::cream);
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void R7LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    // Mini toggle switch: lever up = TL072, lever down = AD712.
    auto r = b.getLocalBounds().toFloat().reduced (4.f);
    const auto c = r.getCentre();
    g.setColour (juce::Colour (0xffb8b8b8));
    g.fillEllipse (c.x - 12.f, c.y - 12.f, 24.f, 24.f);
    g.setColour (juce::Colour (0xff7a7a7a));
    g.drawEllipse (c.x - 12.f, c.y - 12.f, 24.f, 24.f, 1.5f);
    const float dir = b.getToggleState() ? 1.f : -1.f;
    juce::Line<float> lever (c, { c.x, c.y + dir * r.getHeight() * 0.42f });
    g.setColour (juce::Colour (0xffe8e8e8));
    g.drawLine (lever, 6.f);
    g.fillEllipse (lever.getEnd().x - 5.f, lever.getEnd().y - 5.f, 10.f, 10.f);
}

R7Editor::R7Editor (R7Processor& p) : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);
    setupKnob (input, "input", "INPUT", colours::cream);
    setupKnob (output, "output", "OUTPUT", colours::cream);
    setupKnob (level, "level", "LEVEL", colours::cream);
    setupKnob (tone, "tone", "TONE", colours::cream);
    setupKnob (supply, "supply", "SUPPLY", colours::cream);
    setupKnob (maxGain, "maxgain", "MAX GAIN", colours::cream);

    addAndMakeVisible (opAmpSwitch);
    opAmpSwitch.setTooltip ("Op-amp: up TL072, down AD712");
    opAmpAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "opamp", opAmpSwitch);
    opAmpLabel.setJustificationType (juce::Justification::centred);
    opAmpLabel.setFont (juce::FontOptions (11.f, juce::Font::bold));
    addAndMakeVisible (opAmpLabel);
    auto updateOpAmpLabel = [this] { opAmpLabel.setText (opAmpSwitch.getToggleState() ? "TL072\n[AD712]" : "[TL072]\nAD712", juce::dontSendNotification); };
    opAmpSwitch.onStateChange = updateOpAmpLabel;
    updateOpAmpLabel();

    oversampling.addItemList ({ "2x", "4x", "8x" }, 1);
    oversampling.setTooltip ("Oversampling");
    addAndMakeVisible (oversampling);
    osAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "oversampling", oversampling);

    setSize (380, 600);
}

R7Editor::~R7Editor() { setLookAndFeel (nullptr); }

void R7Editor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& text, juce::Colour labelColour)
{
    addAndMakeVisible (k.slider);
    k.slider.setPopupDisplayEnabled (true, true, this);
    k.slider.setDoubleClickReturnValue (true, processor.apvts.getParameter (paramId)->convertFrom0to1 (
                                                  processor.apvts.getParameter (paramId)->getDefaultValue()));
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, paramId, k.slider);
    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, labelColour);
    k.label.setFont (juce::FontOptions (13.f, juce::Font::bold));
    addAndMakeVisible (k.label);
}

void R7Editor::placeKnob (Knob& k, juce::Rectangle<int> area)
{
    k.label.setBounds (area.removeFromBottom (20));
    k.slider.setBounds (area);
}

void R7Editor::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (colours::bar);
    g.fillRect (r.removeFromTop (barHeight));
    g.fillRect (r.removeFromBottom (barHeight));

    g.setGradientFill (juce::ColourGradient (colours::face, 0.f, (float) r.getY(), colours::faceDark, 0.f, (float) r.getBottom(), false));
    g.fillRect (r);

    auto face = r.reduced (24, 16);
    g.setColour (colours::cream);
    g.setFont (juce::FontOptions (30.f, juce::Font::bold));
    g.drawText ("LOW HELL", face.removeFromTop (36), juce::Justification::centred);
    g.setColour (colours::cream.withAlpha (0.4f));
    g.fillRect (face.removeFromTop (2).reduced (100, 0));

    auto bottom = r.withTrimmedBottom (10).removeFromBottom (60);
    g.setColour (colours::cream);
    g.setFont (juce::FontOptions (44.f, juce::Font::bold));
    g.drawText ("R-7", bottom, juce::Justification::centred);
}

void R7Editor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (barHeight).reduced (40, 10);
    placeKnob (input, top.removeFromLeft (top.getWidth() / 2).withSizeKeepingCentre (96, 100));
    placeKnob (output, top.withSizeKeepingCentre (96, 100));

    auto bottomBar = r.removeFromBottom (barHeight).reduced (24, 10);
    oversampling.setBounds (bottomBar.removeFromRight (56).withSizeKeepingCentre (56, 24));
    placeKnob (supply, bottomBar.removeFromLeft (bottomBar.getWidth() / 2).withSizeKeepingCentre (90, 96));
    placeKnob (maxGain, bottomBar.withSizeKeepingCentre (90, 96));

    auto face = r.reduced (20, 0);
    face.removeFromTop (60);
    auto knobs = face.removeFromTop (160);
    placeKnob (level, knobs.removeFromLeft (knobs.getWidth() / 2).withSizeKeepingCentre (140, 150));
    placeKnob (tone, knobs.withSizeKeepingCentre (140, 150));
    auto sw = face.removeFromTop (90).withSizeKeepingCentre (120, 90);
    opAmpSwitch.setBounds (sw.removeFromLeft (50));
    opAmpLabel.setBounds (sw);
}
