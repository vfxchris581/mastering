// AURUM Master — original visual design (dark studio hardware aesthetic, gold accents)
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace aurum
{
namespace colours
{
    inline const juce::Colour background { 0xff0d0f13 };
    inline const juce::Colour panel      { 0xff171a20 };
    inline const juce::Colour panelHi    { 0xff1e222a };
    inline const juce::Colour border     { 0xff2b3039 };
    inline const juce::Colour gold       { 0xffd9a748 };
    inline const juce::Colour goldDim    { 0xff8a6a2e };
    inline const juce::Colour teal       { 0xff4cc2c4 };
    inline const juce::Colour green      { 0xff6cc070 };
    inline const juce::Colour amber      { 0xffe7b43c };
    inline const juce::Colour red        { 0xffe5534b };
    inline const juce::Colour text       { 0xffe6e8eb };
    inline const juce::Colour textDim    { 0xff8b919c };
    inline const juce::Colour track      { 0xff2a2e36 };
}

class AurumLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AurumLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;

    static juce::Font font (float height, bool bold = false);
    /** Draws a module panel with a title strip. */
    static void drawPanel (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title, bool enabled = true);
};

} // namespace aurum
