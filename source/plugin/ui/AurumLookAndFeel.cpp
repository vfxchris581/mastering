#include "AurumLookAndFeel.h"

namespace aurum
{
AurumLookAndFeel::AurumLookAndFeel()
{
    using namespace colours;
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextButton::buttonColourId, panelHi);
    setColour (juce::TextButton::buttonOnColourId, gold);
    setColour (juce::TextButton::textColourOffId, textDim);
    setColour (juce::TextButton::textColourOnId, juce::Colour (0xff15120a));
    setColour (juce::ComboBox::backgroundColourId, panelHi);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, border);
    setColour (juce::ComboBox::arrowColourId, gold);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, goldDim);
    setColour (juce::PopupMenu::highlightedTextColourId, text);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::backgroundColourId, panelHi);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, border);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::ProgressBar::foregroundColourId, gold);
    setColour (juce::ProgressBar::backgroundColourId, track);
    setColour (juce::ScrollBar::thumbColourId, goldDim);
}

juce::Font AurumLookAndFeel::font (float height, bool bold)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

void AurumLookAndFeel::drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, bool enabled)
{
    using namespace colours;
    juce::ColourGradient grad (panelHi, r.getX(), r.getY(), panel, r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (border);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        auto strip = r.removeFromTop (26.0f).reduced (12.0f, 0.0f);
        g.setColour (enabled ? gold : textDim);
        g.setFont (font (12.5f, true));
        g.drawText (title.toUpperCase(), strip, juce::Justification::centredLeft);
        g.setColour (border);
        g.drawHorizontalLine ((int) strip.getBottom(), r.getX() + 10.0f, r.getRight() - 10.0f);
    }
}

void AurumLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    using namespace colours;
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const float ringW = juce::jmax (2.5f, radius * 0.11f);
    const bool enabled = s.isEnabled();
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;

    // track
    juce::Path trackPath;
    trackPath.addCentredArc (c.x, c.y, radius - ringW * 0.5f, radius - ringW * 0.5f, 0.0f, start, end, true);
    g.setColour (colours::track);
    g.strokePath (trackPath, juce::PathStrokeType (ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // value arc (bipolar controls grow from 12 o'clock)
    const float from = bipolar ? (start + end) * 0.5f : start;
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, radius - ringW * 0.5f, radius - ringW * 0.5f, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
    g.setColour (enabled ? gold : textDim);
    g.strokePath (arc, juce::PathStrokeType (ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // knob body
    const float kr = radius - ringW * 2.2f;
    juce::ColourGradient body (juce::Colour (0xff3a3f49), c.x - kr * 0.5f, c.y - kr * 0.7f,
                               juce::Colour (0xff15171c), c.x + kr * 0.5f, c.y + kr * 0.8f, true);
    g.setGradientFill (body);
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour (juce::Colour (0xff0a0b0e));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2, 1.2f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawEllipse (c.x - kr + 1.5f, c.y - kr + 1.5f, kr * 2 - 3, kr * 2 - 3, 1.0f);

    // pointer
    juce::Path ptr;
    const float pw = juce::jmax (2.0f, kr * 0.12f);
    ptr.addRoundedRectangle (-pw * 0.5f, -kr + kr * 0.15f, pw, kr * 0.45f, pw * 0.5f);
    g.setColour (enabled ? text : textDim);
    g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void AurumLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                         juce::Slider::SliderStyle style, juce::Slider& s)
{
    using namespace colours;
    const bool horiz = style == juce::Slider::LinearHorizontal || style == juce::Slider::LinearBar;
    auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    if (horiz)
    {
        auto t = r.withSizeKeepingCentre (r.getWidth(), 4.0f);
        g.setColour (track); g.fillRoundedRectangle (t, 2.0f);
        g.setColour (s.isEnabled() ? gold : textDim);
        g.fillRoundedRectangle (t.withRight (pos), 2.0f);
        g.setColour (text);
        g.fillEllipse (pos - 6.0f, r.getCentreY() - 6.0f, 12.0f, 12.0f);
    }
    else
    {
        auto t = r.withSizeKeepingCentre (4.0f, r.getHeight());
        g.setColour (track); g.fillRoundedRectangle (t, 2.0f);
        g.setColour (gold); g.fillRoundedRectangle (t.withTop (pos), 2.0f);
        g.setColour (text);
        g.fillEllipse (r.getCentreX() - 6.0f, pos - 6.0f, 12.0f, 12.0f);
    }
}

void AurumLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down)
{
    using namespace colours;
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const auto onCol = b.findColour (juce::TextButton::buttonOnColourId);
    juce::Colour fill = on ? onCol : panelHi;
    if (hi) fill = fill.brighter (0.08f);
    if (down) fill = fill.darker (0.15f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? onCol.brighter (0.2f) : border);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

void AurumLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                  .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 2), juce::Justification::centred, 1);
}

juce::Font AurumLookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return font (juce::jmin (13.5f, (float) h * 0.48f), true); }
juce::Font AurumLookAndFeel::getComboBoxFont (juce::ComboBox&) { return font (13.0f); }

void AurumLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    using namespace colours;
    auto r = juce::Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (border);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (gold);
    g.fillPath (arrow);
}

void AurumLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (colours::panel);
    g.setColour (colours::border);
    g.drawRect (0, 0, w, h);
}

} // namespace aurum
