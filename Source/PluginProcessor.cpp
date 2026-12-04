#include "PluginProcessor.h"
#include "PluginEditor.h"

const juce::StringArray BlissPhilProcessor::leslieNames { "SLOW", "FAST" };

static juce::String percent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }

juce::AudioProcessorValueTreeState::ParameterLayout BlissPhilProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto amount = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (percent)));
    };
    // Drawbars: 0 to 8, like the real thing
    auto drawbar = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 8.0f, 1.0f), def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); })));
    };

    amount ("bliss", "Bliss", 0.25f);
    drawbar ("deep", "Deep", 6.0f);
    drawbar ("body", "Body", 8.0f);
    drawbar ("shine", "Shine", 2.0f);
    amount ("organ", "Organ", 0.8f);
    amount ("pluck", "Pluck", 0.5f);
    amount ("pad", "Pad", 0.5f);
    amount ("build", "Build", 0.0f);
    amount ("air", "Air", 0.3f);
    amount ("warble", "Warble", 0.3f);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "leslie", 1 }, "Leslie", leslieNames, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 }, "Volume", NormalisableRange<float> (-24.0f, 6.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")
                                                           .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    return layout;
}

BlissPhilProcessor::BlissPhilProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "BlissPhil", createLayout())
{
    bliss  = parameters.getRawParameterValue ("bliss");
    deep   = parameters.getRawParameterValue ("deep");
    body   = parameters.getRawParameterValue ("body");
    shine  = parameters.getRawParameterValue ("shine");
    organ  = parameters.getRawParameterValue ("organ");
    pluck  = parameters.getRawParameterValue ("pluck");
    pad    = parameters.getRawParameterValue ("pad");
    build  = parameters.getRawParameterValue ("build");
    air    = parameters.getRawParameterValue ("air");
    warble = parameters.getRawParameterValue ("warble");
    leslie = parameters.getRawParameterValue ("leslie");
    volume = parameters.getRawParameterValue ("volume");
}

bool BlissPhilProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void BlissPhilProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, juce::jmax (samplesPerBlock, 32));
    pushSettings();
    engine.reset();
}

void BlissPhilProcessor::pushSettings()
{
    bliss::Settings s;
    s.bliss  = bliss->load();
    s.deep   = deep->load() / 8.0f;
    s.body   = body->load() / 8.0f;
    s.shine  = shine->load() / 8.0f;
    s.organ  = organ->load();
    s.pluck  = pluck->load();
    s.pad    = pad->load();
    s.build  = build->load();
    s.air    = air->load();
    s.warble = warble->load();
    s.leslieFast = leslie->load() > 0.5f;
    s.volume = juce::Decibels::decibelsToGain (volume->load());
    engine.setSettings (s);
}

void BlissPhilProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    pushSettings();

    const int numSamples = buffer.getNumSamples();
    const bool stereo = buffer.getNumChannels() > 1;
    float* left  = buffer.getWritePointer (0);
    float* right = stereo ? buffer.getWritePointer (1) : nullptr;

    // A spare right channel for mono hosts
    float scratch[512];

    auto renderTo = [&] (int start, int end)
    {
        while (start < end)
        {
            const int n = juce::jmin (end - start, 512);
            engine.render (left + start, stereo ? right + start : scratch, n);
            if (! stereo)
                for (int i = 0; i < n; ++i) left[start + i] = 0.5f * (left[start + i] + scratch[i]);
            start += n;
        }
    };

    int position = 0;
    for (const auto metadata : midi)
    {
        const int at = juce::jlimit (0, numSamples, metadata.samplePosition);
        renderTo (position, at);
        position = at;

        const auto m = metadata.getMessage();
        if (m.isNoteOn())                 engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff())           engine.noteOff (m.getNoteNumber());
        else if (m.isSustainPedalOn())    engine.setSustain (true);
        else if (m.isSustainPedalOff())   engine.setSustain (false);
        else if (m.isPitchWheel())        engine.setPitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
        else if (m.isControllerOfType (1)) engine.setModWheel ((float) m.getControllerValue() / 127.0f);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
    }
    renderTo (position, numSamples);

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    hornPhase.store (engine.getHornPhase());
    hornRate.store (engine.getHornRate());
}

void BlissPhilProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void BlissPhilProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (parameters.state.getType()))
            parameters.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* BlissPhilProcessor::createEditor()
{
    return new BlissPhilEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BlissPhilProcessor();
}
