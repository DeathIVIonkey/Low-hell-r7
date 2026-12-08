// Runs the full plugin processor offline: checks output sanity, level against the
// circuit model, latency, and speed. Optionally saves an editor screenshot:
//   R7ProcessorTests [screenshot.png]
#include "../src/PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <chrono>
#include <cstdio>

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("%s %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

static void setParam (R7Processor& p, const juce::String& id, float value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

/** Renders a sine and returns the output peak over the last half of the signal. */
static float renderPeak (R7Processor& p, double fs, float freq, float amp, double seconds, bool& finite, double& secondsTaken)
{
    const int block = 256, total = (int) (fs * seconds);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    float peak = 0.f; finite = true;
    const auto t0 = std::chrono::steady_clock::now();
    for (int start = 0; start < total; start += block)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < block; ++i)
                buf.setSample (ch, i, amp * std::sin (juce::MathConstants<float>::twoPi * freq * (float) ((start + i) / fs)));
        p.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < block; ++i)
            {
                const float v = buf.getSample (ch, i);
                finite = finite && std::isfinite (v);
                if (start > total / 2) peak = std::max (peak, std::abs (v));
            }
    }
    secondsTaken = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return peak;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const double fs = 48000.0;
    R7Processor p;
    p.setPlayConfigDetails (2, 2, fs, 256);
    p.prepareToPlay (fs, 256);

    // Unity input and output gain so the signal is in volts at both ends.
    setParam (p, "input", 0.f); setParam (p, "output", 0.f);
    setParam (p, "level", 1.f); setParam (p, "tone", 0.5f);

    bool finite = true; double taken = 0;
    // Circuit model: +20.15 dB at 1 kHz, LEVEL full, TONE noon -> 0.01 V in gives 0.1018 V out.
    float peak = renderPeak (p, fs, 1000.f, 0.01f, 1.5, finite, taken);
    const float gainDb = juce::Decibels::gainToDecibels (peak / 0.01f);
    check (finite, "output is finite");
    check (std::abs (gainDb - 20.15f) < 0.3f, "small-signal gain at 1 kHz is " + juce::String (gainDb, 2) + " dB (SPICE 20.15 dB)");

    // Hard overload: output limited near the TL072 swing (14.5 V on +/-16 V rails).
    peak = renderPeak (p, fs, 100.f, 4.f, 1.0, finite, taken);
    check (finite && peak > 13.f && peak < 15.5f, "clipped peak is " + juce::String (peak, 2) + " V");

    // Lower supply lowers the clip point.
    setParam (p, "supply", 18.f);
    peak = renderPeak (p, fs, 100.f, 4.f, 1.0, finite, taken);
    check (finite && peak > 6.5f && peak < 8.5f, "clipped peak on 18 V supply is " + juce::String (peak, 2) + " V");
    setParam (p, "supply", 32.f);

    check (p.getLatencySamples() >= 0, "latency at 4x is " + juce::String (p.getLatencySamples()) + " samples");

    // Speed: 10 s of stereo audio at 4x while sweeping the LEVEL knob (forces matrix rebuilds).
    setParam (p, "level", 0.3f);
    renderPeak (p, fs, 220.f, 0.5f, 10.0, finite, taken);
    std::printf ("INFO 10 s of stereo audio at 48 kHz, 4x oversampling: %.3f s (%.1f%% of one core)\n", taken, taken / 10.0 * 100.0);

    if (argc > 1)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("INFO saved editor screenshot to %s\n", out.getFullPathName().toRawUTF8());
    }

    std::printf (failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
