// AURUM Master — parameter-bound controls. Every control is attached to a real parameter
// of the shared engine; there are no decorative or unconnected controls.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "AurumLookAndFeel.h"

namespace aurum
{
/** Rotary knob with title above and live value readout below. */
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& title,
          juce::UndoManager* um, bool large = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider& getSlider() noexcept { return slider; }
    void setLarge (bool l) { large = l; repaint(); }
private:
    juce::Slider slider;
    juce::String title;
    bool large;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** Latching button bound to a boolean parameter. */
class ParamToggle : public juce::TextButton
{
public:
    ParamToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text,
                 juce::UndoManager* um, juce::Colour onColour = colours::gold);
protected:
    using juce::TextButton::clicked;
    void clicked() override;
private:
    juce::UndoManager* undo = nullptr;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

/** Row of mutually exclusive buttons bound to a choice parameter. */
class SegmentedChoice : public juce::Component
{
public:
    SegmentedChoice (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                     const juce::StringArray& labels, juce::UndoManager* um, juce::Colour onColour = colours::gold);
    void resized() override;
    void setTooltips (const juce::StringArray& t);
private:
    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::UndoManager* undo;
    int current = 0;
};

/** Combo box bound to a choice parameter, with a small caption. */
class ParamCombo : public juce::Component
{
public:
    ParamCombo (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& caption);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    juce::ComboBox box;
    juce::String caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

} // namespace aurum
