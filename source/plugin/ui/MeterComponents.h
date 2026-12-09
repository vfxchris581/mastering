// AURUM Master — metering components (fed from the engine's lock-free meters at 30 Hz)
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "AurumLookAndFeel.h"
#include "dsp/LoudnessMeter.h"

namespace aurum
{
/** Stereo peak + RMS bar meter with peak hold and true-peak readout. */
class LevelMeter : public juce::Component
{
public:
    explicit LevelMeter (juce::String label);
    /** All values in dBFS. */
    void update (float peakL, float peakR, float rmsL, float rmsR, float tpHoldL, float tpHoldR);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onReset) onReset(); }
    std::function<void()> onReset;
    static float dbToY (float db, float top, float height);
    /** true-peak read-outs above this level (dBTP) are shown in red */
    void setOverThreshold (float db) { overThreshold = db; }
private:
    juce::String label;
    float overThreshold = 0.0f;
    float dispPk[2] { -100, -100 }, dispRms[2] { -100, -100 }, hold[2] { -100, -100 }, tp[2] { -100, -100 };
    double holdTime[2] { 0, 0 };
};

/** Gain-reduction bar (grows downward), 0..maxDb. */
class GrMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    GrMeter (juce::String label, float maxDb, juce::Colour c);
    void update (float grDb);
    void setLabel (const juce::String& l) { if (l != label) { label = l; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    juce::String label;
    float maxDb, value = 0, hold = 0;
    double holdTime = 0;
    juce::Colour colour;
};

/** Integrated / short-term / momentary LUFS, LRA and true-peak read-outs against a target. */
class LoudnessReadout : public juce::Component
{
public:
    void update (float integrated, float shortTerm, float momentary, float lra, float tpMax, float target, float tolerance, float tpLimit);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onReset) onReset(); }
    std::function<void()> onReset;
    void setCompact (bool c) { compact = c; repaint(); }
private:
    float I = -200, S = -200, M = -200, LRA = 0, TP = -200, target = -14, tol = 1, tpLimit = -1;
    bool compact = false;
};

/** Scrolling short-term / momentary loudness history with the target band. */
class LoudnessGraph : public juce::Component
{
public:
    void setSource (const mdsp::LoudnessMeter* m) { meter = m; }
    void setTarget (float t, float tolerance) { target = t; tol = tolerance; }
    void paint (juce::Graphics&) override;
private:
    const mdsp::LoudnessMeter* meter = nullptr;
    float target = -14.0f, tol = 1.0f;
};

/** Distribution of short-term loudness values. */
class LoudnessHistogram : public juce::Component
{
public:
    void setSource (const mdsp::LoudnessMeter* m) { meter = m; }
    void setTarget (float t, float tolerance) { target = t; tol = tolerance; }
    void paint (juce::Graphics&) override;
private:
    const mdsp::LoudnessMeter* meter = nullptr;
    float target = -14.0f, tol = 1.0f;
};

/** Stereo phase correlation, -1 .. +1. */
class CorrelationMeter : public juce::Component
{
public:
    void update (float c) { value += 0.35f * (c - value); repaint(); }
    void paint (juce::Graphics&) override;
private:
    float value = 1.0f;
};

/** Pair of classic needle VU meters (0 VU = reference dBFS). */
class VuMeter : public juce::Component
{
public:
    void update (float vuL, float vuR) { levelL = vuL; levelR = vuR; repaint(); }
    void setReference (float dbfs) { ref = dbfs; }
    void paint (juce::Graphics&) override;
private:
    void drawDial (juce::Graphics&, juce::Rectangle<float>, float level, const juce::String& name);
    float levelL = 0, levelR = 0, ref = -18.0f;
};

} // namespace aurum
