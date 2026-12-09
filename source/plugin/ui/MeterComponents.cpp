#include "MeterComponents.h"

namespace aurum
{
static juce::String lufsText (float v) { return v <= -199.0f ? juce::String ("-inf") : juce::String (v, 1); }

// ------------------------------------------------------------------------------- LevelMeter
LevelMeter::LevelMeter (juce::String l) : label (std::move (l)) {}

float LevelMeter::dbToY (float db, float top, float height)
{
    // 0..-24 dB occupies the upper 60 % (mastering resolution), -24..-60 the rest
    db = juce::jlimit (-60.0f, 0.0f, db);
    const float norm = db >= -24.0f ? 0.4f + 0.6f * (db + 24.0f) / 24.0f : 0.4f * (db + 60.0f) / 36.0f;
    return top + height * (1.0f - norm);
}

void LevelMeter::update (float pkL, float pkR, float rmsL, float rmsR, float tpL, float tpR)
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float pk[2] = { pkL, pkR }, rm[2] = { rmsL, rmsR };
    for (int c = 0; c < 2; ++c)
    {
        dispPk[c] = pk[c] >= dispPk[c] ? pk[c] : juce::jmax (pk[c], dispPk[c] - 0.9f); // ~27 dB/s fall at 30 Hz
        dispRms[c] = rm[c];
        if (pk[c] >= hold[c] || now - holdTime[c] > 1.8) { hold[c] = pk[c]; holdTime[c] = now; }
    }
    tp[0] = tpL; tp[1] = tpR;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    auto labelArea = r.removeFromBottom (16.0f);
    auto tpArea = r.removeFromTop (28.0f);
    const float scaleW = 22.0f;
    auto scale = r.removeFromRight (scaleW);
    const float top = r.getY() + 2.0f, h = r.getHeight() - 4.0f;

    // scale
    g.setFont (AurumLookAndFeel::font (9.5f));
    for (float db : { 0.0f, -3.0f, -6.0f, -9.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f })
    {
        const float y = dbToY (db, top, h);
        g.setColour (textDim.withAlpha (0.8f));
        g.drawText (juce::String ((int) db), scale.withY (y - 6.0f).withHeight (12.0f), juce::Justification::centredRight);
        g.setColour (border.withAlpha (0.6f));
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
    }

    const float gap = 4.0f;
    const float bw = (r.getWidth() - gap) * 0.5f;
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (r.getX() + c * (bw + gap), top, bw, h);
        g.setColour (track);
        g.fillRoundedRectangle (bar, 2.0f);
        // peak bar with gradient (teal -> amber -> red near 0 dBFS)
        const float yPk = dbToY (dispPk[c], top, h);
        juce::ColourGradient grad (red, 0, top, teal, 0, top + h, false);
        grad.addColour ((dbToY (-1.0f, top, h) - top) / h, amber);
        grad.addColour ((dbToY (-6.0f, top, h) - top) / h, teal.brighter (0.25f));
        g.setGradientFill (grad);
        g.fillRect (bar.withTop (yPk).withTrimmedLeft (bw * 0.15f).withTrimmedRight (bw * 0.15f));
        // RMS overlay
        const float yRms = dbToY (dispRms[c], top, h);
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.fillRect (bar.withTop (yRms));
        // peak hold line
        const float yHold = dbToY (hold[c], top, h);
        g.setColour (hold[c] > -0.05f ? red : text);
        g.fillRect (bar.getX(), yHold - 1.0f, bar.getWidth(), 2.0f);
    }

    // true-peak hold read-outs
    g.setFont (AurumLookAndFeel::font (11.0f, true));
    for (int c = 0; c < 2; ++c)
    {
        auto cell = juce::Rectangle<float> (r.getX() + c * (bw + gap), tpArea.getY(), bw, tpArea.getHeight());
        g.setColour (tp[c] > overThreshold ? red : text);
        g.drawText (lufsText (tp[c]), cell.removeFromTop (14.0f), juce::Justification::centred);
    }
    g.setColour (textDim);
    g.setFont (AurumLookAndFeel::font (9.0f));
    g.drawText ("dBTP", tpArea.removeFromBottom (12.0f).withWidth (r.getWidth()), juce::Justification::centred);
    g.setColour (gold);
    g.setFont (AurumLookAndFeel::font (11.5f, true));
    g.drawText (label, labelArea.withWidth (r.getWidth()), juce::Justification::centred);
}

// ------------------------------------------------------------------------------- GrMeter
GrMeter::GrMeter (juce::String l, float mx, juce::Colour c) : label (std::move (l)), maxDb (mx), colour (c) {}

void GrMeter::update (float gr)
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    value = gr >= value ? gr : juce::jmax (gr, value - 0.6f);
    if (gr >= hold || now - holdTime > 1.5) { hold = gr; holdTime = now; }
    repaint();
}

void GrMeter::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    auto lab = r.removeFromBottom (16.0f);
    auto num = r.removeFromTop (16.0f);
    auto bar = r.reduced (r.getWidth() * 0.25f, 2.0f);
    g.setColour (track);
    g.fillRoundedRectangle (bar, 2.0f);
    const float frac = juce::jlimit (0.0f, 1.0f, value / maxDb);
    g.setColour (colour);
    g.fillRect (bar.withHeight (bar.getHeight() * frac));
    const float hy = bar.getY() + bar.getHeight() * juce::jlimit (0.0f, 1.0f, hold / maxDb);
    g.setColour (text);
    g.fillRect (bar.getX(), hy - 1.0f, bar.getWidth(), 2.0f);
    g.setFont (AurumLookAndFeel::font (10.5f, true));
    g.setColour (text);
    g.drawText (hold > 0.05f ? "-" + juce::String (hold, 1) : juce::String ("0.0"), num, juce::Justification::centred);
    g.setColour (textDim);
    g.setFont (AurumLookAndFeel::font (9.5f, true));
    g.drawText (label, lab, juce::Justification::centred);
}

// ------------------------------------------------------------------------------- LoudnessReadout
void LoudnessReadout::update (float i, float s, float m, float lra, float tpMax, float tgt, float tolerance, float tpl)
{
    I = i; S = s; M = m; LRA = lra; TP = tpMax; target = tgt; tol = tolerance; tpLimit = tpl;
    repaint();
}

void LoudnessReadout::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    auto colourFor = [this] (float v)
    {
        if (v <= -199.0f) return textDim;
        const float d = v - target;
        if (std::abs (d) <= tol) return green;
        if (d > tol) return d > tol + 2.0f ? red : amber;
        return text;
    };
    // integrated (large)
    auto top = r.removeFromTop (compact ? r.getHeight() * 0.55f : r.getHeight() * 0.48f);
    g.setColour (textDim);
    g.setFont (AurumLookAndFeel::font (10.5f, true));
    g.drawText ("INTEGRATED", top.removeFromTop (14.0f), juce::Justification::centred);
    g.setColour (colourFor (I));
    g.setFont (AurumLookAndFeel::font (juce::jmin (34.0f, top.getHeight() * 0.75f), true));
    g.drawText (lufsText (I), top, juce::Justification::centred);
    g.setColour (textDim);
    g.setFont (AurumLookAndFeel::font (10.0f));
    g.drawText ("LUFS  (target " + juce::String (target, 1) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb1")) + juce::String (tol, 1) + ")", r.removeFromTop (13.0f), juce::Justification::centred);

    struct Item { const char* name; juce::String value; juce::Colour col; };
    const Item items[] = {
        { "SHORT-TERM", lufsText (S), colourFor (S) },
        { "MOMENTARY", lufsText (M), text },
        { "LRA", juce::String (LRA, 1) + " LU", text },
        { "TRUE PEAK", lufsText (TP) + " dBTP", TP > tpLimit + 0.05f ? red : text },
    };
    const int n = compact ? 2 : 4;
    const int cols = 2;
    const float cw = r.getWidth() / cols;
    const float rh = r.getHeight() / (float) ((n + 1) / cols);
    for (int k = 0; k < n; ++k)
    {
        auto cell = juce::Rectangle<float> (r.getX() + (k % cols) * cw, r.getY() + (k / cols) * rh, cw, rh).reduced (2.0f);
        g.setColour (textDim);
        g.setFont (AurumLookAndFeel::font (9.5f, true));
        g.drawText (items[k].name, cell.removeFromTop (12.0f), juce::Justification::centred);
        g.setColour (items[k].col);
        g.setFont (AurumLookAndFeel::font (15.0f, true));
        g.drawText (items[k].value, cell, juce::Justification::centred);
    }
}

// ------------------------------------------------------------------------------- LoudnessGraph
void LoudnessGraph::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff101317));
    g.fillRoundedRectangle (r, 4.0f);
    auto plot = r.reduced (4.0f).withTrimmedLeft (24.0f);
    const float lo = -40.0f, hi = 0.0f;
    auto yFor = [&] (float v) { return plot.getBottom() - plot.getHeight() * (juce::jlimit (lo, hi, v) - lo) / (hi - lo); };
    // grid
    g.setFont (AurumLookAndFeel::font (9.0f));
    for (float v = -40.0f; v <= 0.0f; v += 10.0f)
    {
        g.setColour (border.withAlpha (0.7f));
        g.drawHorizontalLine ((int) yFor (v), plot.getX(), plot.getRight());
        g.setColour (textDim);
        g.drawText (juce::String ((int) v), juce::Rectangle<float> (r.getX(), yFor (v) - 6.0f, 24.0f, 12.0f), juce::Justification::centred);
    }
    // target band
    g.setColour (green.withAlpha (0.12f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (plot.getX(), yFor (target + tol), plot.getRight(), yFor (target - tol)));
    if (meter == nullptr) return;
    const uint64_t count = meter->getGraphWriteCount();
    const int visible = juce::jmin ((int) mdsp::LoudnessMeter::kGraphLen - 1, 600); // 60 s
    if (count < 2) return;
    const int pts = (int) juce::jmin<uint64_t> (count, (uint64_t) visible);
    auto xFor = [&] (int k) { return plot.getRight() - plot.getWidth() * (float) (pts - 1 - k) / (float) visible; };
    juce::Path m, s;
    for (int k = 0; k < pts; ++k)
    {
        const uint64_t idx = count - (uint64_t) pts + (uint64_t) k;
        const float mv = meter->getGraphMomentary (idx), sv = meter->getGraphShortTerm (idx);
        const float x = xFor (k);
        if (k == 0) { m.startNewSubPath (x, yFor (mv)); s.startNewSubPath (x, yFor (sv)); }
        else { m.lineTo (x, yFor (mv)); s.lineTo (x, yFor (sv)); }
    }
    g.setColour (teal.withAlpha (0.45f));
    g.strokePath (m, juce::PathStrokeType (1.0f));
    g.setColour (gold);
    g.strokePath (s, juce::PathStrokeType (1.8f));
    g.setColour (textDim);
    g.setFont (AurumLookAndFeel::font (9.0f));
    g.drawText ("SHORT-TERM / MOMENTARY  -  60 s", plot.removeFromTop (12.0f), juce::Justification::centredRight);
}

// ------------------------------------------------------------------------------- LoudnessHistogram
void LoudnessHistogram::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff101317));
    g.fillRoundedRectangle (r, 4.0f);
    auto plot = r.reduced (4.0f);
    auto axis = plot.removeFromBottom (12.0f);
    // show -40 .. 0 LUFS (bins of 0.5 LU from -60)
    const int firstBin = 40, lastBin = 119;
    uint32_t mx = 1;
    if (meter != nullptr) for (int b = firstBin; b <= lastBin; ++b) mx = juce::jmax (mx, meter->getUiHistogram (b));
    const float bw = plot.getWidth() / (float) (lastBin - firstBin + 1);
    // target band
    auto xFor = [&] (float lufs) { return plot.getX() + plot.getWidth() * (lufs + 40.0f) / 40.0f; };
    g.setColour (green.withAlpha (0.12f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (target - tol), plot.getY(), xFor (target + tol), plot.getBottom()));
    if (meter != nullptr)
        for (int b = firstBin; b <= lastBin; ++b)
        {
            const float v = (float) meter->getUiHistogram (b) / (float) mx;
            const float lufs = -60.0f + b * 0.5f;
            g.setColour (std::abs (lufs + 0.25f - target) <= tol ? green : gold.withAlpha (0.85f));
            g.fillRect (plot.getX() + (b - firstBin) * bw + 0.5f, plot.getBottom() - plot.getHeight() * v, juce::jmax (1.0f, bw - 1.0f), plot.getHeight() * v);
        }
    g.setColour (textDim);
    g.setFont (AurumLookAndFeel::font (9.0f));
    for (float v : { -40.0f, -30.0f, -20.0f, -10.0f, 0.0f })
        g.drawText (juce::String ((int) v), juce::Rectangle<float> (xFor (v) - 12.0f, axis.getY(), 24.0f, 12.0f), juce::Justification::centred);
    g.drawText ("SHORT-TERM HISTOGRAM", plot.removeFromTop (12.0f), juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------- Correlation
void CorrelationMeter::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    auto lab = r.removeFromLeft (84.0f);
    g.setColour (textDim);
    g.setFont (AurumLookAndFeel::font (9.5f, true));
    g.drawText ("CORRELATION", lab, juce::Justification::centredLeft);
    auto bar = r.reduced (0.0f, r.getHeight() * 0.3f).withTrimmedLeft (16.0f).withTrimmedRight (16.0f);
    g.setColour (track);
    g.fillRoundedRectangle (bar, 2.0f);
    const float cx = bar.getCentreX();
    const float x = bar.getX() + bar.getWidth() * (value + 1.0f) * 0.5f;
    g.setColour (value < 0.0f ? red : green);
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (cx, x), bar.getY(), juce::jmax (cx, x), bar.getBottom()));
    g.setColour (text);
    g.fillRect (x - 1.0f, bar.getY() - 2.0f, 2.0f, bar.getHeight() + 4.0f);
    g.setColour (textDim);
    g.setFont (AurumLookAndFeel::font (8.5f));
    g.drawText ("-1", bar.withWidth (14.0f).translated (-16.0f, 0), juce::Justification::centred);
    g.drawText ("+1", bar.withX (bar.getRight() + 2.0f).withWidth (14.0f), juce::Justification::centred);
}

// ------------------------------------------------------------------------------- VU
void VuMeter::drawDial (juce::Graphics& g, juce::Rectangle<float> r, float level, const juce::String& name)
{
    using namespace colours;
    g.setColour (juce::Colour (0xffe9dcb8));
    g.fillRoundedRectangle (r, 4.0f);
    const auto pivot = juce::Point<float> (r.getCentreX(), r.getBottom() + r.getHeight() * 0.35f);
    const float len = r.getHeight() * 1.15f;
    auto angleFor = [] (float vu) { return juce::jmap (juce::jlimit (-20.0f, 3.0f, vu), -20.0f, 3.0f, -0.78f, 0.78f); };
    g.setFont (AurumLookAndFeel::font (8.0f, true));
    for (float vu : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
    {
        const float a = angleFor (vu);
        const auto p1 = pivot.getPointOnCircumference (len * 0.86f, a), p2 = pivot.getPointOnCircumference (len * 0.94f, a);
        g.setColour (vu > 0.0f ? juce::Colour (0xffb3261e) : juce::Colour (0xff2b2b2b));
        g.drawLine ({ p1, p2 }, 1.2f);
        if (vu == -20.0f || vu == -10.0f || vu == -5.0f || vu == 0.0f || vu == 3.0f)
        {
            const auto pt = pivot.getPointOnCircumference (len * 1.02f, a);
            g.drawText (juce::String ((int) vu), juce::Rectangle<float> (pt.x - 10.0f, pt.y - 6.0f, 20.0f, 10.0f), juce::Justification::centred);
        }
    }
    const float vuVal = level > 1.0e-9f ? 20.0f * std::log10 (level) - ref : -40.0f;
    const auto tip = pivot.getPointOnCircumference (len * 0.95f, angleFor (vuVal));
    g.setColour (juce::Colour (0xff111111));
    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    g.drawLine ({ pivot, tip }, 1.4f);
    g.restoreState();
    g.setColour (juce::Colour (0xff5a4c2a));
    g.setFont (AurumLookAndFeel::font (9.0f, true));
    g.drawText ("VU " + name, r.removeFromBottom (13.0f), juce::Justification::centred);
}

void VuMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto left = r.removeFromLeft (r.getWidth() * 0.5f).reduced (2.0f);
    drawDial (g, left, levelL, "L");
    drawDial (g, r.reduced (2.0f), levelR, "R");
}

} // namespace aurum
