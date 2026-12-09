#include "PluginEditor.h"

namespace aurum
{
namespace
{
    struct Target { const char* name; float lufs; };
    const Target targets[] = {
        { "Spotify / YouTube  -14 LUFS", -14.0f }, { "Apple Music  -16 LUFS", -16.0f }, { "Amazon / Deezer  -15 LUFS", -15.0f },
        { "Club / Loud  -9 LUFS", -9.0f }, { "CD / Competitive  -11 LUFS", -11.0f }, { "Podcast  -16 LUFS", -16.0f },
        { "Broadcast EBU R128  -23 LUFS", -23.0f }, { "Broadcast ATSC A/85  -24 LKFS", -24.0f },
    };
    const float tolerances[] = { 0.5f, 1.0f, 2.0f, 3.0f };

    float toDb (float lin) { return lin > 1.0e-10f ? 20.0f * std::log10 (lin) : -200.0f; }

    /** Lays out components in a grid of equal cells (nullptr = empty cell). */
    void grid (juce::Rectangle<int> area, int cols, int rows, std::initializer_list<juce::Component*> comps)
    {
        const int cw = area.getWidth() / cols, rh = area.getHeight() / rows;
        int i = 0;
        for (auto* c : comps)
        {
            if (c != nullptr) c->setBounds (area.getX() + (i % cols) * cw, area.getY() + (i / cols) * rh, cw, rh);
            ++i;
        }
    }
}

AurumEditor::AurumEditor (AurumProcessor& p)
    : AudioProcessorEditor (p), proc (p), state (p.getState()), undo (p.getUndoManager())
{
    setLookAndFeel (&laf);
    addAndMakeVisible (canvas);

    if (proc.isStandalone())
    {
        standalone = std::make_unique<StandalonePanel> (proc);
        canvas.addAndMakeVisible (*standalone);
    }

    // ---- header ----
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &prevBtn, &nextBtn, &savePresetBtn, &deletePresetBtn,
                                                             &undoBtn, &redoBtn, &easyBtn, &advBtn, &bypassBtn })
        canvas.addAndMakeVisible (c);
    presetBox.setTextWhenNothingSelected ("Init");
    presetBox.onChange = [this]
    {
        const auto name = presetBox.getText();
        if (name.isNotEmpty() && name != proc.getPresetManager().getCurrentPresetName()) proc.getPresetManager().loadPreset (name);
    };
    prevBtn.onClick = [this] { proc.getPresetManager().loadNext (-1); };
    nextBtn.onClick = [this] { proc.getPresetManager().loadNext (1); };
    savePresetBtn.onClick = [this] { savePresetDialog(); };
    deletePresetBtn.onClick = [this] { deletePresetDialog(); };
    proc.getPresetManager().onPresetChanged = [this] { refreshPresetList(); };
    undoBtn.onClick = [this] { undo.undo(); };
    redoBtn.onClick = [this] { undo.redo(); };
    easyBtn.setClickingTogglesState (false);
    advBtn.setClickingTogglesState (false);
    easyBtn.onClick = [this] { setAdvanced (false); };
    advBtn.onClick = [this] { setAdvanced (true); };
    bypassBtn.setTooltip ("Global bypass (latency compensated)");
    refreshPresetList();

    // ---- compressor ----
    for (auto* c : std::initializer_list<juce::Component*> { &compOn, &cRatio, &cAttack, &cRelease, &cThreshold, &cInput, &cKnee, &cMakeup,
                                                             &cMix, &cLink, &cWidth, &cSideThr, &cHpf, &cLpf, &cStereo, &cAutoRel,
                                                             &cAutoMakeup, &grA, &grB })
        canvas.addAndMakeVisible (c);
    cAutoRel.setTooltip ("Program-dependent release: fast recovery after transient gain reduction, slow on sustained material");
    cAutoMakeup.setTooltip ("Slow automatic gain compensation of the average gain reduction");
    cLink.getSlider().setTooltip ("Mid/Side link: 0 % = independent Mid and Side detection, 100 % = both follow the larger reduction");
    grB.setTooltip ("Side gain reduction (in Stereo mode: the side GR implied by GR Width)");
    cWidth.getSlider().setTooltip ("Gain-reduction width: side GR relative to mid GR. <100 % preserves stereo width under compression");

    // ---- maximizer ----
    for (auto* c : std::initializer_list<juce::Component*> { &limOn, &mode, &mInput, &mCeiling, &mLoPunch, &mDetail, &mDrive, &mTransients,
                                                             &mBalance, &mAmount, &mSat, &mResponse, &mLoFreq, &mHiFreq, &truePeakBtn,
                                                             &grLim, &grClip, &actLow, &actHigh })
        canvas.addAndMakeVisible (c);
    mode.setTooltips ({ "CLEAR: maximum transparency and dynamic preservation",
                        "TIGHT: controlled loudness, tighter low end",
                        "PUNCHY: transient-selective clipping keeps drum attacks and avoids ducking",
                        "LOUD: aggressive maximisation with controlled saturation" });
    mAmount.getSlider().setTooltip ("100 % = all peak control by the look-ahead limiter. Lower values hand more peak control to the oversampled soft clipper");
    truePeakBtn.setTooltip ("Inter-sample (true) peak limiting to the output ceiling");

    // ---- meters ----
    for (auto* c : std::initializer_list<juce::Component*> { &inMeter, &outMeter, &readout, &graph, &histogram, &correlation, &vu,
                                                             &targetBox, &toleranceBox, &resetMetersBtn })
        canvas.addAndMakeVisible (c);
    graph.setSource (&proc.getEngine().outputLoudness());
    histogram.setSource (&proc.getEngine().outputLoudness());
    int id = 1;
    for (auto& t : targets) targetBox.addItem (t.name, id++);
    for (int i = 0; i < 4; ++i) toleranceBox.addItem (juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (tolerances[i], 1) + " LU", i + 1);
    auto ui = proc.getUiState();
    targetBox.setSelectedId ((int) ui.getProperty ("targetIndex", 1), juce::dontSendNotification);
    toleranceBox.setSelectedId ((int) ui.getProperty ("toleranceIndex", 2), juce::dontSendNotification);
    targetBox.onChange = [this] { proc.getUiState().setProperty ("targetIndex", targetBox.getSelectedId(), nullptr); applyTarget(); };
    toleranceBox.onChange = [this] { proc.getUiState().setProperty ("toleranceIndex", toleranceBox.getSelectedId(), nullptr); applyTarget(); };
    auto resetMeters = [this]
    {
        auto& e = proc.getEngine();
        e.outputLoudness().requestReset(); e.inputLoudness().requestReset();
        e.outputMeters().requestHoldReset(); e.inputMeters().requestHoldReset();
    };
    resetMetersBtn.onClick = resetMeters;
    readout.onReset = resetMeters;
    inMeter.onReset = resetMeters;
    outMeter.onReset = resetMeters;
    resetMetersBtn.setTooltip ("Reset integrated loudness, LRA, histogram and peak holds");
    applyTarget();

    // ---- monitoring / dither ----
    for (auto* c : std::initializer_list<juce::Component*> { &diffBtn, &cgBtn, &solo, &ditherBits, &noiseShape, &infoLabel, &warnLabel })
        canvas.addAndMakeVisible (c);
    diffBtn.setTooltip ("Listen to the difference between processed and original (what the processing adds/removes)");
    cgBtn.setTooltip ("Constant-gain monitoring: compensates the loudness increase so comparisons are fair. Monitoring only - turn off before bouncing in a DAW");
    infoLabel.setFont (AurumLookAndFeel::font (11.0f));
    infoLabel.setColour (juce::Label::textColourId, colours::textDim);
    warnLabel.setFont (AurumLookAndFeel::font (11.5f, true));
    warnLabel.setColour (juce::Label::textColourId, colours::amber);
    warnLabel.setJustificationType (juce::Justification::centredRight);

    advanced = (bool) ui.getProperty ("advanced", false);
    setResizable (true, true);
    const int h = canvasHeight();
    getConstrainer()->setFixedAspectRatio ((double) kDesignW / (double) h);
    setResizeLimits (kDesignW / 2, h / 2, kDesignW * 2, h * 2);
    const int w = (int) ui.getProperty ("editorWidth", (int) (kDesignW * 0.9));
    setSize (w, juce::roundToInt (w * (double) h / kDesignW));
    setAdvanced (advanced);
    startTimerHz (30);
}

AurumEditor::~AurumEditor()
{
    proc.getPresetManager().onPresetChanged = nullptr;
    setLookAndFeel (nullptr);
}

void AurumEditor::paint (juce::Graphics& g) { g.fillAll (colours::background); }

void AurumEditor::resized()
{
    const float scale = (float) getWidth() / (float) kDesignW;
    canvas.setBounds (0, 0, kDesignW, canvasHeight());
    canvas.setTransform (juce::AffineTransform::scale (scale));
    proc.getUiState().setProperty ("editorWidth", getWidth(), nullptr);
}

void AurumEditor::setAdvanced (bool adv)
{
    advanced = adv;
    proc.getUiState().setProperty ("advanced", adv, nullptr);
    easyBtn.setToggleState (! adv, juce::dontSendNotification);
    advBtn.setToggleState (adv, juce::dontSendNotification);
    layoutCanvas();
    canvas.repaint();
}

void AurumEditor::applyTarget()
{
    const int ti = juce::jlimit (1, (int) std::size (targets), targetBox.getSelectedId());
    const int toli = juce::jlimit (1, 4, toleranceBox.getSelectedId());
    target = targets[ti - 1].lufs;
    tolerance = tolerances[toli - 1];
    graph.setTarget (target, tolerance);
    histogram.setTarget (target, tolerance);
}

void AurumEditor::refreshPresetList()
{
    auto& pm = proc.getPresetManager();
    presetBox.clear (juce::dontSendNotification);
    presetBox.addSectionHeading ("Factory");
    int id = 1;
    for (auto& n : pm.getFactoryPresetNames()) presetBox.addItem (n, id++);
    const auto user = pm.getUserPresetNames();
    if (! user.isEmpty())
    {
        presetBox.addSectionHeading ("User");
        for (auto& n : user) presetBox.addItem (n, id++);
    }
    const auto cur = pm.getCurrentPresetName();
    bool found = false;
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == cur) { presetBox.setSelectedItemIndex (i, juce::dontSendNotification); found = true; break; }
    if (! found) presetBox.setText (cur, juce::dontSendNotification);
    deletePresetBtn.setEnabled (! pm.isFactoryPreset (cur));
}

void AurumEditor::savePresetDialog()
{
    auto* w = new juce::AlertWindow ("Save Preset", "Name for the new user preset:", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.getPresetManager().isFactoryPreset (proc.getPresetManager().getCurrentPresetName())
                                  ? juce::String ("My Preset") : proc.getPresetManager().getCurrentPresetName());
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<AurumEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (safe == nullptr || result != 1) return;
        const auto name = w->getTextEditorContents ("name");
        if (! safe->proc.getPresetManager().savePreset (name))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Save Preset",
                                                    "Could not save \"" + name + "\" (factory names are reserved).");
    }), true);
}

void AurumEditor::deletePresetDialog()
{
    auto& pm = proc.getPresetManager();
    const auto name = pm.getCurrentPresetName();
    if (pm.isFactoryPreset (name)) return;
    juce::Component::SafePointer<AurumEditor> safe (this);
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete Preset", "Delete user preset \"" + name + "\"?",
                                        "Delete", "Cancel", this,
                                        juce::ModalCallbackFunction::create ([safe, name] (int r)
                                        {
                                            if (safe != nullptr && r == 1) safe->proc.getPresetManager().deletePreset (name);
                                        }));
}

// ------------------------------------------------------------------------------------------ layout

void AurumEditor::layoutCanvas()
{
    const int W = kDesignW;
    int y = 0;
    headerArea = { 0, 0, W, 56 };
    {
        auto r = headerArea.reduced (12, 12);
        r.removeFromLeft (230); // logo
        prevBtn.setBounds (r.removeFromLeft (30)); r.removeFromLeft (4);
        presetBox.setBounds (r.removeFromLeft (250)); r.removeFromLeft (4);
        nextBtn.setBounds (r.removeFromLeft (30)); r.removeFromLeft (8);
        savePresetBtn.setBounds (r.removeFromLeft (62)); r.removeFromLeft (4);
        deletePresetBtn.setBounds (r.removeFromLeft (66));
        bypassBtn.setBounds (r.removeFromRight (84)); r.removeFromRight (16);
        advBtn.setBounds (r.removeFromRight (96)); r.removeFromRight (4);
        easyBtn.setBounds (r.removeFromRight (64)); r.removeFromRight (16);
        redoBtn.setBounds (r.removeFromRight (58)); r.removeFromRight (4);
        undoBtn.setBounds (r.removeFromRight (58));
    }
    y = 56;
    if (standalone != nullptr)
    {
        standalone->setBounds (12, y + 4, W - 24, kStandaloneH - 8);
        y += kStandaloneH;
    }
    const int H = canvasHeight();
    bottomArea = { 12, H - 70, W - 24, 60 };
    auto body = juce::Rectangle<int> (12, y + 6, W - 24, bottomArea.getY() - y - 14);

    const bool adv = advanced;
    // components only present in the advanced view
    for (juce::Component* c : std::initializer_list<juce::Component*> { &cThreshold, &cInput, &cKnee, &cMakeup, &cMix, &cLink, &cWidth,
                                                                        &cSideThr, &cHpf, &cLpf, &cStereo, &cAutoRel, &cAutoMakeup, &grB,
                                                                        &mDrive, &mTransients, &mBalance, &mAmount, &mSat, &mResponse,
                                                                        &mLoFreq, &mHiFreq, &truePeakBtn, &grClip, &actLow, &actHigh,
                                                                        &graph, &histogram, &correlation, &vu, &ditherBits, &noiseShape,
                                                                        &toleranceBox })
        c->setVisible (adv);

    const int gap = 10;
    const int compW = adv ? 384 : 330, meterW = adv ? 360 : 392;
    compArea = body.removeFromLeft (compW);
    body.removeFromLeft (gap);
    meterArea = body.removeFromRight (meterW);
    body.removeFromRight (gap);
    maxArea = body;

    // ---------------- compressor ----------------
    {
        auto r = compArea.reduced (10, 0).withTrimmedTop (30).withTrimmedBottom (10);
        auto titleRow = juce::Rectangle<int> (compArea.getRight() - 64, compArea.getY() + 4, 54, 20);
        compOn.setBounds (titleRow);
        if (! adv)
        {
            auto meters = r.removeFromRight (44);
            grA.setBounds (meters.withTrimmedTop (20).withTrimmedBottom (20));
            r.removeFromRight (6);
            const int kh = r.getHeight() / 3;
            cRatio.setBounds (r.removeFromTop (kh).reduced (24, 4));
            cAttack.setBounds (r.removeFromTop (kh).reduced (24, 4));
            cRelease.setBounds (r.reduced (24, 4));
            cRatio.setLarge (true); cAttack.setLarge (true); cRelease.setLarge (true);
        }
        else
        {
            cRatio.setLarge (false); cAttack.setLarge (false); cRelease.setLarge (false);
            auto meters = r.removeFromRight (64);
            auto m1 = meters.removeFromLeft (32), m2 = meters;
            grA.setBounds (m1.withTrimmedTop (6).withTrimmedBottom (120));
            grB.setBounds (m2.withTrimmedTop (6).withTrimmedBottom (120));
            r.removeFromRight (6);
            auto stereoRow = r.removeFromTop (28);
            cStereo.setBounds (stereoRow.removeFromLeft (160));
            stereoRow.removeFromLeft (8);
            cAutoRel.setBounds (stereoRow.removeFromLeft (70)); stereoRow.removeFromLeft (6);
            cAutoMakeup.setBounds (stereoRow.removeFromLeft (80));
            r.removeFromTop (8);
            grid (r, 4, 4, { &cThreshold, &cRatio, &cAttack, &cRelease,
                             &cInput, &cKnee, &cMakeup, &cMix,
                             &cLink, &cWidth, &cSideThr, nullptr,
                             &cHpf, &cLpf, nullptr, nullptr });
        }
    }

    // ---------------- maximizer ----------------
    {
        auto r = maxArea.reduced (12, 0).withTrimmedTop (30).withTrimmedBottom (10);
        limOn.setBounds (maxArea.getRight() - 64, maxArea.getY() + 4, 54, 20);
        mode.setBounds (r.removeFromTop (adv ? 34 : 44));
        r.removeFromTop (8);
        if (! adv)
        {
            auto meters = r.removeFromRight (44);
            grLim.setBounds (meters.withTrimmedTop (20).withTrimmedBottom (20));
            r.removeFromRight (6);
            auto big = r.removeFromTop ((int) (r.getHeight() * 0.58f));
            mInput.setBounds (big.removeFromLeft (big.getWidth() / 2).reduced (8));
            mCeiling.setBounds (big.reduced (8));
            mLoPunch.setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (28, 4));
            mDetail.setBounds (r.reduced (28, 4));
            mLoPunch.setLarge (true); mDetail.setLarge (true);
        }
        else
        {
            mLoPunch.setLarge (false); mDetail.setLarge (false);
            auto meters = r.removeFromRight (128);
            grid (meters.withTrimmedBottom (meters.getHeight() / 2), 4, 1, { &grLim, &grClip, &actLow, &actHigh });
            truePeakBtn.setBounds (meters.getX() + 6, meters.getCentreY() + 10, meters.getWidth() - 12, 28);
            r.removeFromRight (6);
            auto big = r.removeFromTop ((int) (r.getHeight() * 0.34f));
            mInput.setBounds (big.removeFromLeft (big.getWidth() / 2).reduced (6));
            mCeiling.setBounds (big.reduced (6));
            grid (r, 4, 3, { &mLoPunch, &mDetail, &mTransients, &mBalance,
                             &mDrive, &mSat, &mAmount, &mResponse,
                             &mLoFreq, &mHiFreq, nullptr, nullptr });
        }
    }

    // ---------------- meters ----------------
    {
        auto r = meterArea.reduced (10, 0).withTrimmedTop (30).withTrimmedBottom (10);
        auto targetRow = r.removeFromBottom (26);
        resetMetersBtn.setBounds (targetRow.removeFromRight (58));
        targetRow.removeFromRight (4);
        if (adv) { toleranceBox.setBounds (targetRow.removeFromRight (82)); targetRow.removeFromRight (4); }
        targetBox.setBounds (targetRow);
        r.removeFromBottom (6);
        if (! adv)
        {
            auto meters = r.removeFromLeft (180);
            inMeter.setBounds (meters.removeFromLeft (86));
            meters.removeFromLeft (8);
            outMeter.setBounds (meters);
            r.removeFromLeft (10);
            readout.setCompact (false);
            readout.setBounds (r.withTrimmedTop (r.getHeight() / 6).withTrimmedBottom (r.getHeight() / 6));
        }
        else
        {
            auto top = r.removeFromTop (250);
            auto meters = top.removeFromLeft (170);
            inMeter.setBounds (meters.removeFromLeft (81));
            meters.removeFromLeft (8);
            outMeter.setBounds (meters);
            top.removeFromLeft (8);
            readout.setCompact (false);
            readout.setBounds (top);
            r.removeFromTop (6);
            vu.setBounds (r.removeFromTop (70));
            r.removeFromTop (6);
            correlation.setBounds (r.removeFromTop (18));
            r.removeFromTop (6);
            graph.setBounds (r.removeFromTop ((r.getHeight() - 6) / 2));
            r.removeFromTop (6);
            histogram.setBounds (r);
        }
    }

    // ---------------- bottom bar ----------------
    {
        auto r = bottomArea.reduced (12, 10);
        monitorArea = r;
        auto row = r.withTrimmedTop (14);
        diffBtn.setBounds (row.removeFromLeft (100)); row.removeFromLeft (6);
        cgBtn.setBounds (row.removeFromLeft (120)); row.removeFromLeft (10);
        solo.setBounds (row.removeFromLeft (300)); row.removeFromLeft (16);
        if (adv)
        {
            auto d = r.removeFromRight (380);
            ditherArea = d;
            ditherBits.setBounds (d.removeFromLeft (140)); d.removeFromLeft (8);
            noiseShape.setBounds (d.removeFromLeft (150));
            row = row.withRight (ditherArea.getX() - 10);
        }
        warnLabel.setBounds (row.removeFromTop (row.getHeight() / 2));
        infoLabel.setBounds (row);
    }
}

void AurumEditor::Canvas::resized() {}

void AurumEditor::Canvas::paint (juce::Graphics& g)
{
    auto& e = ed;
    g.fillAll (colours::background);
    // header
    auto h = e.headerArea.toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1d23), 0, 0, colours::background, 0, h.getBottom(), false));
    g.fillRect (h);
    g.setColour (colours::border);
    g.drawHorizontalLine ((int) h.getBottom() - 1, 0.0f, h.getRight());
    // logo: original wordmark
    g.setColour (colours::gold);
    g.setFont (AurumLookAndFeel::font (26.0f, true));
    g.drawText ("AURUM", 16, 10, 110, 34, juce::Justification::centredLeft);
    g.setColour (colours::text);
    g.setFont (AurumLookAndFeel::font (14.0f));
    g.drawText ("MASTER", 112, 16, 80, 24, juce::Justification::centredLeft);
    g.setColour (colours::goldDim);
    g.fillRect (16.0f, 44.0f, 170.0f, 1.5f);

    AurumLookAndFeel::drawPanel (g, e.compArea.toFloat(), "Mastering Compressor", true);
    AurumLookAndFeel::drawPanel (g, e.maxArea.toFloat(), "Intelligent Loudness Maximizer", true);
    AurumLookAndFeel::drawPanel (g, e.meterArea.toFloat(), "Metering  -  ITU-R BS.1770-4 / EBU R128", true);
    AurumLookAndFeel::drawPanel (g, e.bottomArea.toFloat(), {}, true);
    g.setColour (colours::textDim);
    g.setFont (AurumLookAndFeel::font (10.5f, true));
    g.drawText ("MONITORING", e.monitorArea.getX(), e.monitorArea.getY() - 2, 200, 14, juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------------------ meters

void AurumEditor::timerCallback()
{
    auto& eng = proc.getEngine();
    auto& im = eng.inputMeters();
    auto& om = eng.outputMeters();
    inMeter.update (toDb (im.takePeak (0)), toDb (im.takePeak (1)), toDb (im.getRms (0)), toDb (im.getRms (1)),
                    toDb (im.getHoldTruePeak (0)), toDb (im.getHoldTruePeak (1)));
    outMeter.update (toDb (om.takePeak (0)), toDb (om.takePeak (1)), toDb (om.getRms (0)), toDb (om.getRms (1)),
                     toDb (om.getHoldTruePeak (0)), toDb (om.getHoldTruePeak (1)));
    im.takeTruePeak (0); im.takeTruePeak (1); om.takeTruePeak (0); om.takeTruePeak (1);

    const auto params = proc.getEngineParams();
    const bool ms = params.compStereoMode == mdsp::CompStereoMode::midSide;
    grA.setLabel (ms ? "GR M" : "GR");
    grB.setLabel (ms ? "GR S" : "GR S*");
    grA.update (eng.takeCompGrA());
    grB.update (eng.takeCompGrB());
    grLim.update (eng.takeLimiterGr());
    grClip.update (eng.takeClipDb());
    actLow.update (eng.takeLowPunch());
    actHigh.update (eng.takeHighDetail());

    auto& ol = eng.outputLoudness();
    const float tpMax = toDb (juce::jmax (om.getHoldTruePeak (0), om.getHoldTruePeak (1)));
    readout.update (ol.getIntegrated(), ol.getShortTerm(), ol.getMomentary(), ol.getLoudnessRange(), tpMax, target, tolerance,
                    (float) params.limCeilingDb);
    outMeter.setOverThreshold ((float) params.limCeilingDb + 0.05f);
    correlation.update (om.getCorrelation());
    vu.update (om.getVu (0), om.getVu (1));
    if (graph.isVisible()) graph.repaint();
    if (histogram.isVisible()) histogram.repaint();

    undoBtn.setEnabled (undo.canUndo());
    redoBtn.setEnabled (undo.canRedo());
    if (presetBox.getText() != proc.getPresetManager().getCurrentPresetName() && ! presetBox.isPopupActive()) refreshPresetList();

    juce::StringArray warn;
    if (params.globalBypass) warn.add ("BYPASSED");
    if (params.difference) warn.add ("DIFFERENCE");
    if (params.constantGain) warn.add ("CONSTANT GAIN " + juce::String (eng.getConstantGainDb(), 1) + " dB");
    if (params.solo != mdsp::MonitorSolo::off) warn.add ("SOLO");
    warnLabel.setText (warn.isEmpty() ? juce::String() : "Monitoring active: " + warn.joinIntoString (" | ") + "  (not for bouncing)",
                       juce::dontSendNotification);
    const double sr = eng.getSampleRate();
    infoLabel.setText (juce::String (sr / 1000.0, 1) + " kHz  |  " + juce::String (eng.getOversamplingFactor()) + "x OS  |  latency "
                           + juce::String (eng.getLatencySamples()) + " smp (" + juce::String (1000.0 * eng.getLatencySamples() / sr, 1) + " ms)  |  64-bit float",
                       juce::dontSendNotification);
}

} // namespace aurum
