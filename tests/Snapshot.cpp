// Renders the plugin window to a PNG so the layout can be checked without a DAW.
// Usage: BlissSnapshot out.png [bliss 0..1]
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

class SnapshotApp : public juce::JUCEApplicationBase
{
public:
    const juce::String getApplicationName() override { return "BlissSnapshot"; }
    const juce::String getApplicationVersion() override { return "1"; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted (const juce::String&) override {}
    void suspended() override {}
    void resumed() override {}
    void shutdown() override {}
    void systemRequestedQuit() override { quit(); }
    void unhandledException (const std::exception*, const juce::String&, int) override {}

    void initialise (const juce::String& args) override
    {
        auto values = juce::StringArray::fromTokens (args, true);
        auto out = juce::File (values[0]);
        auto p = std::make_unique<BlissPhilProcessor>();
        if (values.size() >= 2)
            p->parameters.getParameter ("bliss")->setValueNotifyingHost (values[1].getFloatValue());
        p->hornPhase = 0.12f;
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            out.deleteFile();
            juce::FileOutputStream os (out);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
        p.reset();
        quit();
    }
};

START_JUCE_APPLICATION (SnapshotApp)
