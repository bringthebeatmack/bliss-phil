#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class BlissLook : public juce::LookAndFeel_V4
{
public:
    BlissLook();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle, juce::Slider&) override;

    juce::Image logo;        // Upgraded, on the big knob, turning with it
    juce::Image artistLogo;  // Bring The Beat Mack, top right

    static const juce::Colour background, panel, track, green, text, dimText;
};

// A row of buttons for a choice parameter (SLOW / FAST).
class SegmentedControl : public juce::Component
{
public:
    SegmentedControl (juce::RangedAudioParameter& parameter, const juce::StringArray& labels);
    void resized() override;

private:
    void showSelected (int index);
    juce::OwnedArray<juce::TextButton> buttons;
    juce::ParameterAttachment attachment;
};

// An organ drawbar: pull it down for more.
class Drawbar : public juce::Component
{
public:
    Drawbar (juce::RangedAudioParameter& parameter, float resetValue);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void setFromY (float y);
    juce::RangedAudioParameter& parameter;
    juce::ParameterAttachment attachment;
    float value = 0, resetValue;
};

// Top view of a Leslie cabinet, spinning at the real speed.
class LeslieView : public juce::Component, private juce::Timer
{
public:
    explicit LeslieView (BlissPhilProcessor&);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    BlissPhilProcessor& processor;
};

class BlissPhilEditor : public juce::AudioProcessorEditor
{
public:
    explicit BlissPhilEditor (BlissPhilProcessor&);
    ~BlissPhilEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using Attachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    void setUpKnob (juce::Slider&, double resetValue, bool big, bool accent = false);

    BlissPhilProcessor& processor;
    BlissLook look;

    juce::Slider blissKnob, organKnob, pluckKnob, padKnob, airKnob, warbleKnob, buildKnob, volumeKnob;
    std::unique_ptr<Attachment> blissAttachment, organAttachment, pluckAttachment, padAttachment, airAttachment, warbleAttachment,
                                buildAttachment, volumeAttachment;
    Drawbar deepBar, bodyBar, shineBar;
    LeslieView leslieView;
    SegmentedControl leslieSpeed;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlissPhilEditor)
};
