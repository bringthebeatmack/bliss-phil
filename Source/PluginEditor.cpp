#include "PluginEditor.h"
#include "BinaryData.h"

// Upgraded look: green on black, same family as Phil Ter and Drum Phil.
const juce::Colour BlissLook::background { 0xff050605 };
const juce::Colour BlissLook::panel      { 0xff0e100f };
const juce::Colour BlissLook::track      { 0xff1c211e };
const juce::Colour BlissLook::green      { 0xff39ff6e };
const juce::Colour BlissLook::text       { 0xffe8ece9 };
const juce::Colour BlissLook::dimText    { 0xff7c8780 };

BlissLook::BlissLook()
{
    setColour (juce::Slider::textBoxHighlightColourId, green.withAlpha (0.4f));
    logo       = juce::ImageCache::getFromMemory (BinaryData::upgradedlogo_png, BinaryData::upgradedlogo_pngSize);
    artistLogo = juce::ImageCache::getFromMemory (BinaryData::btbmlogo_png, BinaryData::btbmlogo_pngSize);
}

void BlissLook::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                  float sliderPos, float startAngle, float endAngle, juce::Slider& slider)
{
    using namespace juce;

    const auto bounds    = Rectangle<int> (x, y, width, height).toFloat();
    const bool big       = slider.getProperties()["big"];
    const auto outer     = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    // The big knob's glow spreads wider, so leave it more room
    const auto radius    = big ? outer / 1.2f : outer - 6.0f;
    const auto centre    = bounds.getCentre();
    const auto ringWidth = jmax (3.0f, radius * 0.1f);
    const auto arcRadius = radius - ringWidth * 0.5f;
    const auto angle     = startAngle + sliderPos * (endAngle - startAngle);

    Path trackArc;
    trackArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (track);
    g.strokePath (trackArc, PathStrokeType (ringWidth, PathStrokeType::curved, PathStrokeType::rounded));

    if (sliderPos > 0.001f)
    {
        Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
        // The big knob glows more the further it goes
        const float glow = big ? 0.12f + 0.3f * sliderPos : 0.18f;
        g.setColour (green.withAlpha (glow));
        g.strokePath (valueArc, PathStrokeType (ringWidth * (big ? 2.2f + 1.6f * sliderPos : 2.2f), PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (green);
        g.strokePath (valueArc, PathStrokeType (ringWidth, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const auto knobRadius = radius - ringWidth * 2.2f;
    const auto knobBounds = Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre);
    g.setGradientFill (ColourGradient (Colour (0xff1d2220), centre.x, knobBounds.getY(),
                                       Colour (0xff080a09), centre.x, knobBounds.getBottom(), false));
    g.fillEllipse (knobBounds);
    g.setColour (green.withAlpha (0.25f));
    g.drawEllipse (knobBounds, 1.2f);

    if (big && logo.isValid())
    {
        const auto logoArea = knobBounds.reduced (knobRadius * 0.07f);
        const auto scale    = jmin (logoArea.getWidth() / (float) logo.getWidth(),
                                    logoArea.getHeight() / (float) logo.getHeight());
        const auto midAngle = (startAngle + endAngle) * 0.5f;
        const auto transform = AffineTransform::translation (-logo.getWidth() * 0.5f, -logo.getHeight() * 0.5f)
                                   .scaled (scale)
                                   .rotated (angle - midAngle)
                                   .translated (centre.x, centre.y);
        Graphics::ScopedSaveState state (g);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImageTransformed (logo, transform);
        return;
    }

    const auto pointerWidth  = jmax (2.5f, knobRadius * 0.08f);
    const auto pointerLength = knobRadius * 0.45f;
    Path pointer;
    pointer.addRoundedRectangle (-pointerWidth * 0.5f, -knobRadius + knobRadius * 0.12f,
                                 pointerWidth, pointerLength, pointerWidth * 0.5f);
    g.setColour (text);
    g.fillPath (pointer, AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

//==============================================================================

SegmentedControl::SegmentedControl (juce::RangedAudioParameter& parameter, const juce::StringArray& labels)
    : attachment (parameter, [this] (float value) { showSelected (juce::roundToInt (value)); })
{
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setColour (juce::TextButton::buttonColourId, BlissLook::track);
        b->setColour (juce::TextButton::buttonOnColourId, BlissLook::green);
        b->setColour (juce::TextButton::textColourOffId, BlissLook::dimText);
        b->setColour (juce::TextButton::textColourOnId, BlissLook::background);
        b->setColour (juce::ComboBox::outlineColourId, BlissLook::background);
        int edges = 0;
        if (i > 0) edges |= juce::Button::ConnectedOnLeft;
        if (i < labels.size() - 1) edges |= juce::Button::ConnectedOnRight;
        b->setConnectedEdges (edges);
        b->onClick = [this, i] { attachment.setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    attachment.sendInitialUpdate();
}

void SegmentedControl::showSelected (int index)
{
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == index, juce::dontSendNotification);
}

void SegmentedControl::resized()
{
    auto area = getLocalBounds();
    const auto width = area.getWidth() / juce::jmax (1, buttons.size());
    for (auto* b : buttons)
        b->setBounds (b == buttons.getLast() ? area : area.removeFromLeft (width));
}

//==============================================================================

Drawbar::Drawbar (juce::RangedAudioParameter& p, float reset)
    : parameter (p),
      attachment (p, [this] (float v) { value = v; repaint(); }),
      resetValue (reset)
{
    attachment.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void Drawbar::paint (juce::Graphics& g)
{
    using namespace juce;
    auto area = getLocalBounds().toFloat();
    const float travel = area.getHeight() - 34.0f;
    const float pulled = travel * value / 8.0f;
    const float slotWidth = 14.0f;

    // The slot it slides out of
    g.setColour (BlissLook::track);
    g.fillRoundedRectangle (area.withSizeKeepingCentre (slotWidth, area.getHeight()).withHeight (area.getHeight()), slotWidth * 0.5f);

    // Step marks 1 to 8
    g.setColour (BlissLook::dimText.withAlpha (0.5f));
    for (int i = 1; i <= 8; ++i)
    {
        const float y = 26.0f + travel * (float) i / 8.0f;
        g.fillRect (area.getX(), y, 4.0f, 1.0f);
        g.fillRect (area.getRight() - 4.0f, y, 4.0f, 1.0f);
    }

    // The rod, pulled down to the current setting
    const float rodWidth = 8.0f;
    g.setColour (Colour (0xff2c332f));
    g.fillRect (area.getCentreX() - rodWidth * 0.5f, area.getY(), rodWidth, 6.0f + pulled);

    // The handle on the end
    auto handle = Rectangle<float> (area.getWidth() - 10.0f, 26.0f).withCentre ({ area.getCentreX(), 13.0f + pulled });
    const float lit = value / 8.0f;
    g.setColour (BlissLook::green.withAlpha (0.12f + 0.25f * lit));
    g.fillRoundedRectangle (handle.expanded (3.0f), 7.0f);
    g.setColour (value > 0 ? BlissLook::green : BlissLook::track.brighter (0.4f));
    g.fillRoundedRectangle (handle, 5.0f);
    g.setColour (BlissLook::background);
    g.setFont (FontOptions (14.0f, Font::bold));
    g.drawText (String (roundToInt (value)), handle, Justification::centred);
}

void Drawbar::setFromY (float y)
{
    const float travel = (float) getHeight() - 34.0f;
    const float v = juce::jlimit (0.0f, 8.0f, std::round ((y - 13.0f) / travel * 8.0f));
    attachment.setValueAsPartOfGesture (v);
}

void Drawbar::mouseDown (const juce::MouseEvent& e) { attachment.beginGesture(); setFromY ((float) e.y); }
void Drawbar::mouseDrag (const juce::MouseEvent& e) { setFromY ((float) e.y); }
void Drawbar::mouseUp (const juce::MouseEvent&)     { attachment.endGesture(); }
void Drawbar::mouseDoubleClick (const juce::MouseEvent&) { attachment.setValueAsCompleteGesture (resetValue); }

//==============================================================================

LeslieView::LeslieView (BlissPhilProcessor& p) : processor (p)
{
    startTimerHz (40);
}

void LeslieView::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto area = getLocalBounds().toFloat().reduced (4.0f);
    const float size = jmin (area.getWidth(), area.getHeight());
    const auto cabinet = Rectangle<float> (size, size).withCentre (area.getCentre());
    const auto centre = cabinet.getCentre();
    const float radius = size * 0.5f;
    const float speed = jlimit (0.0f, 1.0f, (processor.hornRate.load() - 0.8f) / 5.9f);

    g.setColour (BlissLook::track);
    g.fillEllipse (cabinet);
    g.setColour (BlissLook::green.withAlpha (0.15f + 0.35f * speed));
    g.drawEllipse (cabinet.reduced (1.0f), 1.5f);

    // The horn: two bells on a spinning arm, one of them a dummy
    const float angle = processor.hornPhase.load() * MathConstants<float>::twoPi;
    const float arm = radius * 0.78f;
    Path horn;
    horn.startNewSubPath (-arm, 0.0f);
    horn.lineTo (arm, 0.0f);
    g.setColour (BlissLook::dimText);
    g.strokePath (horn, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded),
                  AffineTransform::rotation (angle).translated (centre));

    Path bell;
    bell.startNewSubPath (arm * 0.45f, -radius * 0.06f);
    bell.lineTo (arm, -radius * 0.2f);
    bell.lineTo (arm, radius * 0.2f);
    bell.lineTo (arm * 0.45f, radius * 0.06f);
    bell.closeSubPath();
    g.setColour (BlissLook::green);
    g.fillPath (bell, AffineTransform::rotation (angle).translated (centre));
    g.setColour (BlissLook::green.withAlpha (0.35f));
    g.fillPath (bell, AffineTransform::rotation (angle + MathConstants<float>::pi).translated (centre));

    g.setColour (BlissLook::panel);
    g.fillEllipse (Rectangle<float> (radius * 0.2f, radius * 0.2f).withCentre (centre));
}

//==============================================================================

BlissPhilEditor::BlissPhilEditor (BlissPhilProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      deepBar (*p.parameters.getParameter ("deep"), 6.0f),
      bodyBar (*p.parameters.getParameter ("body"), 8.0f),
      shineBar (*p.parameters.getParameter ("shine"), 2.0f),
      leslieView (p),
      leslieSpeed (*p.parameters.getParameter ("leslie"), BlissPhilProcessor::leslieNames)
{
    setLookAndFeel (&look);

    setUpKnob (blissKnob, 0.25, true);
    setUpKnob (organKnob, 0.8, false);
    setUpKnob (pluckKnob, 0.5, false);
    setUpKnob (padKnob, 0.5, false);
    setUpKnob (buildKnob, 0.0, false, true);
    setUpKnob (airKnob, 0.3, false);
    setUpKnob (warbleKnob, 0.3, false);
    setUpKnob (volumeKnob, 0.0, false);

    addAndMakeVisible (deepBar);
    addAndMakeVisible (bodyBar);
    addAndMakeVisible (shineBar);
    addAndMakeVisible (leslieView);
    addAndMakeVisible (leslieSpeed);

    blissAttachment  = std::make_unique<Attachment> (processor.parameters, "bliss", blissKnob);
    organAttachment  = std::make_unique<Attachment> (processor.parameters, "organ", organKnob);
    pluckAttachment  = std::make_unique<Attachment> (processor.parameters, "pluck", pluckKnob);
    padAttachment    = std::make_unique<Attachment> (processor.parameters, "pad", padKnob);
    buildAttachment  = std::make_unique<Attachment> (processor.parameters, "build", buildKnob);
    airAttachment    = std::make_unique<Attachment> (processor.parameters, "air", airKnob);
    warbleAttachment = std::make_unique<Attachment> (processor.parameters, "warble", warbleKnob);
    volumeAttachment = std::make_unique<Attachment> (processor.parameters, "volume", volumeKnob);

    setSize (780, 564);
}

BlissPhilEditor::~BlissPhilEditor()
{
    setLookAndFeel (nullptr);
}

void BlissPhilEditor::setUpKnob (juce::Slider& knob, double resetValue, bool big, bool accent)
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 110, 22);
    knob.setDoubleClickReturnValue (true, resetValue);
    knob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    knob.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    knob.setColour (juce::Slider::textBoxTextColourId, big || accent ? BlissLook::green : BlissLook::text);
    knob.getProperties().set ("big", big);
    knob.setMouseDragSensitivity (big ? 320 : 220);
    addAndMakeVisible (knob);
}

void BlissPhilEditor::paint (juce::Graphics& g)
{
    using namespace juce;

    g.fillAll (BlissLook::background);
    auto area = getLocalBounds().toFloat().reduced (10.0f);
    g.setColour (BlissLook::panel);
    g.fillRoundedRectangle (area, 14.0f);
    g.setColour (BlissLook::green.withAlpha (0.12f));
    g.drawRoundedRectangle (area, 14.0f, 1.0f);

    // Name, top left
    g.setColour (BlissLook::green.withAlpha (0.18f));
    g.setFont (FontOptions (32.0f, Font::bold).withKerningFactor (0.12f));
    for (auto offset : { Point<int> (-1, 0), Point<int> (1, 0), Point<int> (0, -1), Point<int> (0, 1) })
        g.drawText ("BLISS PHIL", 30 + offset.x, 22 + offset.y, 320, 40, Justification::centredLeft);
    g.setColour (BlissLook::text);
    g.drawText ("BLISS PHIL", 30, 22, 320, 40, Justification::centredLeft);

    // Bring The Beat Mack, top right
    if (look.artistLogo.isValid())
        g.drawImage (look.artistLogo, Rectangle<float> ((float) getWidth() - 34.0f - 150.0f, 20.0f, 150.0f, 52.0f),
                     RectanglePlacement::xRight | RectanglePlacement::yMid | RectanglePlacement::onlyReduceInSize);

    // Section headings
    g.setColour (BlissLook::dimText);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.15f));
    const auto bars = deepBar.getBounds().getUnion (shineBar.getBounds());
    g.drawText ("DRAWBARS", bars.getX() - 10, bars.getY() - 26, bars.getWidth() + 20, 18, Justification::centred);
    g.drawText ("LESLIE", leslieSpeed.getX(), bars.getY() - 26, leslieSpeed.getWidth(), 18, Justification::centred);

    g.setFont (FontOptions (12.0f, Font::bold).withKerningFactor (0.1f));
    for (auto [bar, name] : { std::pair<Component*, const char*> { &deepBar, "DEEP" }, { &bodyBar, "BODY" }, { &shineBar, "SHINE" } })
        g.drawText (name, bar->getX() - 10, bar->getBottom() + 6, bar->getWidth() + 20, 16, Justification::centred);

    // The big one
    g.setColour (BlissLook::green);
    g.setFont (FontOptions (15.0f, Font::bold).withKerningFactor (0.35f));
    g.drawText ("BLISS", blissKnob.getX(), blissKnob.getBottom() + 2, blissKnob.getWidth(), 20, Justification::centred);

    // Divider and the small knobs' names
    g.setColour (BlissLook::track);
    g.fillRect (30, 376, getWidth() - 60, 1);
    g.setColour (BlissLook::dimText);
    g.setFont (FontOptions (12.0f, Font::bold).withKerningFactor (0.1f));
    for (auto [knob, name] : { std::pair<Component*, const char*> { &organKnob, "ORGAN" }, { &pluckKnob, "PLUCK" }, { &padKnob, "PAD" },
                               { &airKnob, "AIR" }, { &warbleKnob, "WARBLE" }, { &buildKnob, "BUILD" }, { &volumeKnob, "VOLUME" } })
    {
        g.setColour (knob == &buildKnob ? BlissLook::green : BlissLook::dimText);
        g.drawText (name, knob->getX(), knob->getBottom() + 2, knob->getWidth(), 16, Justification::centred);
    }

    // Label along the bottom
    g.setColour (BlissLook::green);
    g.setFont (FontOptions (14.0f, Font::bold).withKerningFactor (0.35f));
    g.drawText ("UPGRADED", 0, getHeight() - 46, getWidth(), 22, Justification::centred);
}

void BlissPhilEditor::resized()
{
    const int bigSize = 256;
    blissKnob.setBounds ((getWidth() - bigSize) / 2, 62, bigSize, bigSize + 24);

    // Drawbars on the left
    const int barWidth = 40, barGap = 14, barTop = 124, barHeight = 196;
    const int barsLeft = 52;
    deepBar.setBounds (barsLeft, barTop, barWidth, barHeight);
    bodyBar.setBounds (barsLeft + barWidth + barGap, barTop, barWidth, barHeight);
    shineBar.setBounds (barsLeft + 2 * (barWidth + barGap), barTop, barWidth, barHeight);

    // Leslie on the right
    const int leslieWidth = 156;
    const int leslieLeft = getWidth() - 52 - leslieWidth;
    leslieView.setBounds (leslieLeft + 8, barTop, leslieWidth - 16, leslieWidth - 16);
    leslieSpeed.setBounds (leslieLeft, barTop + barHeight - 28, leslieWidth, 28);

    // Bottom row
    const int left = 40, columns = 7;
    const int colWidth = (getWidth() - 2 * left) / columns;
    juce::Slider* knobs[] = { &organKnob, &pluckKnob, &padKnob, &airKnob, &warbleKnob, &buildKnob, &volumeKnob };
    for (int i = 0; i < columns; ++i)
        knobs[i]->setBounds (left + i * colWidth + (colWidth - 100) / 2, 392, 100, 96);
}
