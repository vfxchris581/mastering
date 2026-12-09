// AURUM Master — editor: Easy and Advanced views on a resizable, vector-scaled canvas
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/AurumLookAndFeel.h"
#include "ui/Controls.h"
#include "ui/MeterComponents.h"
#include "standalone/StandalonePanel.h"

namespace aurum
{
class AurumEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AurumEditor (AurumProcessor&);
    ~AurumEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kDesignW = 1240;
    static constexpr int kDesignH = 800;
    static constexpr int kStandaloneH = 72;

private:
    /** Fixed-size design surface, scaled as a whole to the window size (crisp vector graphics). */
    class Canvas : public juce::Component
    {
    public:
        explicit Canvas (AurumEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override;
        void resized() override;
        AurumEditor& ed;
    };

    void timerCallback() override;
    void setAdvanced (bool adv);
    void layoutCanvas();
    void refreshPresetList();
    void savePresetDialog();
    void deletePresetDialog();
    void applyTarget();
    int canvasHeight() const { return kDesignH + (standalone != nullptr ? kStandaloneH : 0); }

    AurumProcessor& proc;
    juce::AudioProcessorValueTreeState& state;
    juce::UndoManager& undo;
    AurumLookAndFeel laf;
    juce::TooltipWindow tooltips { this, 600 };
    Canvas canvas { *this };
    bool advanced = false;
    juce::Rectangle<int> compArea, maxArea, meterArea, bottomArea, headerArea, ditherArea, monitorArea;

    // header
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, savePresetBtn { "Save" }, deletePresetBtn { "Delete" },
                     undoBtn { "Undo" }, redoBtn { "Redo" }, easyBtn { "Easy" }, advBtn { "Advanced" };
    ParamToggle bypassBtn { state, pid::bypass, "Bypass", &undo, colours::red };

    // compressor
    ParamToggle compOn { state, pid::compOn, "On", &undo };
    Knob cRatio { state, pid::compRatio, "Ratio", &undo }, cAttack { state, pid::compAttack, "Attack", &undo },
         cRelease { state, pid::compRelease, "Release", &undo }, cThreshold { state, pid::compThreshold, "Threshold", &undo },
         cInput { state, pid::compInput, "Input", &undo }, cKnee { state, pid::compKnee, "Knee", &undo },
         cMakeup { state, pid::compMakeup, "Makeup", &undo }, cMix { state, pid::compMix, "Mix", &undo },
         cLink { state, pid::compMsLink, "M/S Link", &undo }, cWidth { state, pid::compGrWidth, "GR Width", &undo },
         cSideThr { state, pid::compSideThr, "Side Thr", &undo }, cHpf { state, pid::compScHpf, "SC HPF", &undo },
         cLpf { state, pid::compScLpf, "SC LPF", &undo };
    SegmentedChoice cStereo { state, pid::compStereo, { "Stereo", "Mid/Side" }, &undo };
    ParamToggle cAutoRel { state, pid::compAutoRelease, "Auto Rel", &undo }, cAutoMakeup { state, pid::compAutoMakeup, "Auto Gain", &undo };
    GrMeter grA { "GR M", 12.0f, colours::red }, grB { "GR S", 12.0f, colours::red };

    // maximizer
    ParamToggle limOn { state, pid::limOn, "On", &undo };
    SegmentedChoice mode { state, pid::limMode, { "CLEAR", "TIGHT", "PUNCHY", "LOUD" }, &undo };
    Knob mInput { state, pid::limInput, "Input Gain", &undo, true }, mCeiling { state, pid::limCeiling, "Output Ceiling", &undo, true },
         mLoPunch { state, pid::loPunch, "LoPunch", &undo }, mDetail { state, pid::detail, "Detail", &undo },
         mDrive { state, pid::drive, "Drive", &undo }, mTransients { state, pid::transients, "Transients", &undo },
         mBalance { state, pid::balance, "Balance", &undo }, mAmount { state, pid::limAmount, "Limiter Amt", &undo },
         mSat { state, pid::saturation, "Saturation", &undo }, mResponse { state, pid::trResponse, "Response", &undo },
         mLoFreq { state, pid::loPunchFreq, "LoPunch Freq", &undo }, mHiFreq { state, pid::detailFreq, "Detail Freq", &undo };
    ParamToggle truePeakBtn { state, pid::truePeak, "True Peak", &undo };
    GrMeter grLim { "LIMIT", 12.0f, colours::red }, grClip { "CLIP", 4.0f, colours::amber },
            actLow { "PUNCH", 9.0f, colours::teal }, actHigh { "DETAIL", 9.0f, colours::teal };

    // meters
    LevelMeter inMeter { "IN" }, outMeter { "OUT" };
    LoudnessReadout readout;
    LoudnessGraph graph;
    LoudnessHistogram histogram;
    CorrelationMeter correlation;
    VuMeter vu;
    juce::ComboBox targetBox, toleranceBox;
    juce::TextButton resetMetersBtn { "Reset" };

    // monitoring + dither
    ParamToggle diffBtn { state, pid::difference, "Difference", &undo, colours::teal },
                cgBtn { state, pid::constantGain, "Constant Gain", &undo, colours::teal };
    SegmentedChoice solo { state, pid::solo, { "Stereo", "Mid", "Side", "Left", "Right" }, &undo, colours::teal };
    ParamCombo ditherBits { state, pid::ditherBits, "Dither" }, noiseShape { state, pid::noiseShape, "Noise Shaping" };
    juce::Label infoLabel, warnLabel;

    std::unique_ptr<StandalonePanel> standalone;
    float target = -14.0f, tolerance = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AurumEditor)
};

} // namespace aurum
