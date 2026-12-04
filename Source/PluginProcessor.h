#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "BlissEngine.h"

class BlissPhilProcessor : public juce::AudioProcessor
{
public:
    BlissPhilProcessor();
    ~BlissPhilProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Bliss Phil"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const juce::StringArray leslieNames;

    juce::AudioProcessorValueTreeState parameters;

    // For the spinning Leslie in the window
    std::atomic<float> hornPhase { 0.0f }, hornRate { 0.8f };

private:
    void pushSettings();

    bliss::Engine engine;
    std::atomic<float>* bliss = nullptr;
    std::atomic<float>* deep = nullptr;
    std::atomic<float>* body = nullptr;
    std::atomic<float>* shine = nullptr;
    std::atomic<float>* organ = nullptr;
    std::atomic<float>* pluck = nullptr;
    std::atomic<float>* pad = nullptr;
    std::atomic<float>* build = nullptr;
    std::atomic<float>* air = nullptr;
    std::atomic<float>* warble = nullptr;
    std::atomic<float>* leslie = nullptr;
    std::atomic<float>* volume = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlissPhilProcessor)
};
