// Checks the plugin wrapper: MIDI in, sound out, settings saved and restored.
#include "../Source/PluginProcessor.h"
#include <cstdio>

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const int block = 480;

    BlissPhilProcessor p;
    p.setRateAndBufferSizeDetails (48000.0, block);
    p.prepareToPlay (48000.0, block);

    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;

    // Nothing played: silence
    float peak = 0;
    for (int b = 0; b < 20; ++b) { midi.clear(); p.processBlock (buffer, midi); peak = juce::jmax (peak, buffer.getMagnitude (0, block)); }
    check (peak < 1.0e-6f, "silent with no notes");

    // A note part way through a block
    midi.clear();
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 200);
    p.processBlock (buffer, midi);
    check (buffer.getMagnitude (0, 0, 200) < 1.0e-6f && buffer.getMagnitude (0, 200, block - 200) > 1.0e-4f, "note starts on the right sample, no lag");
    peak = 0;
    for (int b = 0; b < 50; ++b) { midi.clear(); p.processBlock (buffer, midi); peak = juce::jmax (peak, buffer.getMagnitude (0, block)); }
    check (peak > 0.02f && peak < 0.9f, "held note at a sensible level");

    midi.clear();
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    p.processBlock (buffer, midi);
    float tail = 0;
    for (int b = 0; b < 1500; ++b) { midi.clear(); p.processBlock (buffer, midi); if (b > 1400) tail = juce::jmax (tail, buffer.getMagnitude (0, block)); }
    check (tail < 1.0e-3f, "dies away after note off");

    // Settings round trip
    p.parameters.getParameter ("bliss")->setValueNotifyingHost (0.9f);
    p.parameters.getParameter ("leslie")->setValueNotifyingHost (1.0f);
    p.parameters.getParameter ("shine")->setValueNotifyingHost (p.parameters.getParameter ("shine")->convertTo0to1 (7.0f));
    juce::MemoryBlock state;
    p.getStateInformation (state);

    BlissPhilProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    check (std::abs (q.parameters.getRawParameterValue ("bliss")->load() - 0.9f) < 0.01f
           && q.parameters.getRawParameterValue ("leslie")->load() > 0.5f
           && std::abs (q.parameters.getRawParameterValue ("shine")->load() - 7.0f) < 0.01f, "settings saved and restored");

    // Mono host
    BlissPhilProcessor m;
    juce::AudioProcessor::BusesLayout mono;
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    check (m.setBusesLayout (mono), "mono output accepted");
    m.prepareToPlay (44100.0, 256);
    juce::AudioBuffer<float> monoBuffer (1, 256);
    midi.clear(); midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 90), 0);
    for (int b = 0; b < 20; ++b) { m.processBlock (monoBuffer, midi); midi.clear(); }
    check (monoBuffer.getMagnitude (0, 256) > 0.0f, "plays in mono");

    std::printf ("\n%s\n", failures == 0 ? "All processor tests passed." : "SOME TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
