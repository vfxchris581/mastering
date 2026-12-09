#include "Controls.h"

namespace aurum
{
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& t,
            juce::UndoManager* um, bool lg)
    : title (t), large (lg)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.setDoubleClickReturnValue (true, 0.0); // replaced by the attachment's default below
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
    if (um != nullptr) slider.onDragStart = [um] { um->beginNewTransaction(); };
    slider.onValueChange = [this] { repaint(); };
    slider.setTooltip (title);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (large ? 20 : 16);
    r.removeFromBottom (large ? 20 : 16);
    slider.setBounds (r);
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (isEnabled() ? colours::text : colours::textDim);
    g.setFont (AurumLookAndFeel::font (large ? 13.5f : 11.5f, true));
    g.drawFittedText (title.toUpperCase(), r.removeFromTop (large ? 20 : 16), juce::Justification::centred, 1, 0.6f);
    g.setColour (colours::gold.withAlpha (isEnabled() ? 1.0f : 0.5f));
    g.setFont (AurumLookAndFeel::font (large ? 13.5f : 11.5f));
    g.drawText (slider.getTextFromValue (slider.getValue()), r.removeFromBottom (large ? 20 : 16), juce::Justification::centred);
}

// ------------------------------------------------------------------------------------------

ParamToggle::ParamToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text,
                          juce::UndoManager* um, juce::Colour onColour)
    : juce::TextButton (text)
{
    setClickingTogglesState (true);
    setColour (juce::TextButton::buttonOnColourId, onColour);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *this);
    undo = um;
}

void ParamToggle::clicked()
{
    // called before the attachment updates the parameter, so the change starts a new undo step
    if (undo != nullptr) undo->beginNewTransaction();
    juce::TextButton::clicked();
}

// ------------------------------------------------------------------------------------------

SegmentedChoice::SegmentedChoice (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                                  const juce::StringArray& labels, juce::UndoManager* um, juce::Colour onColour)
    : undo (um)
{
    auto* param = state.getParameter (paramId);
    jassert (param != nullptr);
    attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
    {
        current = juce::roundToInt (v);
        for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == current, juce::dontSendNotification);
    }, um);
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setColour (juce::TextButton::buttonOnColourId, onColour);
        b->setClickingTogglesState (false);
        b->onClick = [this, i]
        {
            if (undo != nullptr) undo->beginNewTransaction();
            attachment->setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (b);
    }
    attachment->sendInitialUpdate();
}

void SegmentedChoice::setTooltips (const juce::StringArray& t)
{
    for (int i = 0; i < juce::jmin (t.size(), buttons.size()); ++i) buttons[i]->setTooltip (t[i]);
}

void SegmentedChoice::resized()
{
    auto r = getLocalBounds();
    const int n = buttons.size();
    if (n == 0) return;
    const int gap = 4;
    const int w = (r.getWidth() - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i)
        buttons[i]->setBounds (r.getX() + i * (w + gap), r.getY(), i == n - 1 ? r.getRight() - (r.getX() + i * (w + gap)) : w, r.getHeight());
}

// ------------------------------------------------------------------------------------------

ParamCombo::ParamCombo (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& cap)
    : caption (cap)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
        box.addItemList (p->choices, 1);
    addAndMakeVisible (box);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramId, box);
}

void ParamCombo::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (16);
    box.setBounds (r);
}

void ParamCombo::paint (juce::Graphics& g)
{
    g.setColour (colours::textDim);
    g.setFont (AurumLookAndFeel::font (11.0f, true));
    g.drawText (caption.toUpperCase(), getLocalBounds().removeFromTop (16), juce::Justification::centredLeft);
}

} // namespace aurum
