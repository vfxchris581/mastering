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
    class Canvas : public juce::Component
    {
    public:
        explicit Canvas (AurumEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override;
        AurumEditor& ed;
    };

    void timerCallback() override;
    void setAdvanced (bool adv);
    void layoutCanvas();
    void refreshPresetList();
    void savePresetDialog();
    void deletePresetDialog();
    void applyTarget();
    void setParam (const char* id, float value);
    int canvasHeight() const { return kDesignH + (standalone != nullptr ? kStandaloneH : 0); }
    static void caption (juce::Label& l, const juce::String& text);

    AurumProcessor& proc;
    juce::AudioProcessorValueTreeState& state;
    juce::UndoManager& undo;
    AurumLookAndFeel laf;
    juce::TooltipWindow tooltips { this, 600 };
    Canvas canvas { *this };
    bool advanced = false;
    juce::Rectangle<int> compArea, maxArea, clipArea, meterArea, bottomArea, headerArea, monitorArea;

    // header
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, savePresetBtn { "Save" }, deletePresetBtn { "Delete" },
                     undoBtn { "Undo" }, redoBtn { "Redo" }, easyBtn { "Easy" }, advBtn { "Advanced" };
    ParamToggle bypassBtn { state, pid::bypass, "Bypass", &undo, colours::red };

    // bus compressor
    ParamToggle compOn { state, pid::compOn, "On", &undo };
    Knob cThreshold { state, pid::compThreshold, "Threshold", &undo, true }, cMakeup { state, pid::compMakeup, "Makeup", &undo },
         cMix { state, pid::compMix, "Mix", &undo }, cLink { state, pid::compLink, "Stereo Link", &undo },
         cHpf { state, pid::compScHpf, "SC HPF", &undo }, cLpf { state, pid::compScLpf, "SC LPF", &undo };
    SegmentedChoice cRatio { state, pid::compRatio, { "2", "4", "10" }, &undo },
                    cAttack { state, pid::compAttack, { ".1", ".3", "1", "3", "10", "30" }, &undo },
                    cRelease { state, pid::compRelease, { ".1", ".3", ".6", "1.2", "Auto" }, &undo };
    juce::Label ratioLabel, attackLabel, releaseLabel;
    ParamToggle cAutoGain { state, pid::compAutoGain, "Auto Gain", &undo }, cExtSc { state, pid::compExtSc, "Ext SC", &undo, colours::teal };
    GrMeter grL { "GR L", 20.0f, colours::red }, grR { "GR R", 20.0f, colours::red };

    // maximizer
    ParamToggle limOn { state, pid::limOn, "On", &undo };
    Knob mThreshold { state, pid::limThreshold, "Threshold", &undo, true }, mCeiling { state, pid::limCeiling, "Ceiling", &undo },
         mCharacter { state, pid::limCharacter, "Character", &undo, true };
    juce::TextButton ceil10 { "-1.0" }, ceil03 { "-0.3" };
    ParamToggle truePeakBtn { state, pid::truePeak, "True Peak", &undo };
    juce::Label charFast, charSmooth;
    GrMeter grLim { "LIMIT", 12.0f, colours::red }, grProt { "TP", 3.0f, colours::amber };

    // soft clip
    ParamToggle clipOn { state, pid::clipOn, "On", &undo };
    Knob sAmount { state, pid::clipAmount, "Soft Clip", &undo, true }, sShape { state, pid::clipShape, "Shape", &undo },
         sHarm { state, pid::clipHarmonics, "Harmonics", &undo };
    GrMeter grClip { "CLIP", 6.0f, colours::amber };

    // meters + I/O
    Knob inGain { state, pid::inputGain, "Input", &undo }, outGain { state, pid::outputGain, "Output", &undo };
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
