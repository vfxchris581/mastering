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

void AurumEditor::caption (juce::Label& l, const juce::String& text)
{
    l.setText (text, juce::dontSendNotification);
    l.setFont (AurumLookAndFeel::font (11.0f, true));
    l.setColour (juce::Label::textColourId, colours::textDim);
    l.setJustificationType (juce::Justification::centredLeft);
}

void AurumEditor::setParam (const char* id, float value)
{
    if (auto* p = state.getParameter (id))
    {
        undo.beginNewTransaction();
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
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
    easyBtn.onClick = [this] { setAdvanced (false); };
    advBtn.onClick = [this] { setAdvanced (true); };
    bypassBtn.setTooltip ("Global bypass (latency compensated A/B against the original)");
    refreshPresetList();

    // ---- bus compressor ----
    for (auto* c : std::initializer_list<juce::Component*> { &compOn, &cThreshold, &cMakeup, &cMix, &cLink, &cHpf, &cLpf, &cRatio, &cAttack,
                                                             &cRelease, &ratioLabel, &attackLabel, &releaseLabel, &cAutoGain, &cExtSc, &grL, &grR })
        canvas.addAndMakeVisible (c);
    caption (ratioLabel, "RATIO");
    caption (attackLabel, "ATTACK (ms)");
    caption (releaseLabel, "RELEASE (s)");
    cRatio.setTooltips ({ "2:1 - gentle glue", "4:1 - firmer control", "10:1 - near limiting" });
    cRelease.setTooltips ({ "0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto: program dependent - fast after transients, slow on sustained compression" });
    cAutoGain.setTooltip ("Automatic gain compensation for the threshold/ratio setting");
    cExtSc.setTooltip ("Key the compressor from the plug-in's external side-chain input (enable the side-chain bus in your DAW)");
    cLink.getSlider().setTooltip ("Stereo link: 100 % = both channels receive identical gain reduction (image cannot shift)");

    // ---- maximizer ----
    for (auto* c : std::initializer_list<juce::Component*> { &limOn, &mThreshold, &mCeiling, &mCharacter, &ceil10, &ceil03, &truePeakBtn,
                                                             &charFast, &charSmooth, &grLim, &grProt })
        canvas.addAndMakeVisible (c);
    ceil10.onClick = [this] { setParam (pid::limCeiling, -1.0f); };
    ceil03.onClick = [this] { setParam (pid::limCeiling, -0.3f); };
    ceil10.setTooltip ("Streaming target: -1.0 dBTP");
    ceil03.setTooltip ("CD / loud target: -0.3 dBTP");
    caption (charFast, "FAST");
    caption (charSmooth, "SMOOTH");
    charSmooth.setJustificationType (juce::Justification::centredRight);
    mThreshold.getSlider().setTooltip ("Peaks at the threshold are raised to the ceiling: lower = louder");
    mCharacter.getSlider().setTooltip ("0 fast & aggressive  -  5 balanced & punchy  -  10 smooth & transparent");
    truePeakBtn.setTooltip ("Inter-sample (true) peak limiting to the ceiling");
    grProt.setTooltip ("True-peak output protection activity");

    // ---- soft clip ----
    for (auto* c : std::initializer_list<juce::Component*> { &clipOn, &sAmount, &sShape, &sHarm, &grClip })
        canvas.addAndMakeVisible (c);
    sShape.getSlider().setTooltip ("Clipping curve: smooth round knee to firm knee");
    sHarm.getSlider().setTooltip ("0 % symmetric (odd harmonics) - higher values add even-order harmonics");

    // ---- meters ----
    for (auto* c : std::initializer_list<juce::Component*> { &inGain, &outGain, &inMeter, &outMeter, &readout, &graph, &histogram,
                                                             &correlation, &vu, &targetBox, &toleranceBox, &resetMetersBtn })
        canvas.addAndMakeVisible (c);
    outGain.getSlider().setTooltip ("Output gain after true-peak protection (attenuation only)");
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
    diffBtn.setTooltip ("Listen to the difference between processed and original");
    cgBtn.setTooltip ("Constant-gain monitoring: compensates the loudness increase for fair comparisons. Turn off before bouncing");
    infoLabel.setFont (AurumLookAndFeel::font (11.0f));
    infoLabel.setColour (juce::Label::textColourId, colours::textDim);
    warnLabel.setFont (AurumLookAndFeel::font (11.5f, true));
    warnLabel.setColour (juce::Label::textColourId, colours::amber);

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
    headerArea = { 0, 0, W, 56 };
    {
        auto r = headerArea.reduced (12, 12);
        r.removeFromLeft (230);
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
    int y = 56;
    if (standalone != nullptr) { standalone->setBounds (12, y + 4, W - 24, kStandaloneH - 8); y += kStandaloneH; }
    const int H = canvasHeight();
    bottomArea = { 12, H - 70, W - 24, 60 };
    auto body = juce::Rectangle<int> (12, y + 6, W - 24, bottomArea.getY() - y - 14);

    const bool adv = advanced;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &cLink, &cHpf, &cLpf, &cAutoGain, &cExtSc, &truePeakBtn, &grProt,
                                                                        &sShape, &sHarm, &graph, &histogram, &correlation, &vu,
                                                                        &ditherBits, &noiseShape, &toleranceBox })
        c->setVisible (adv);

    const int gap = 10;
    compArea = body.removeFromLeft (adv ? 380 : 360); body.removeFromLeft (gap);
    maxArea = body.removeFromLeft (adv ? 300 : 330);  body.removeFromLeft (gap);
    clipArea = body.removeFromLeft (adv ? 170 : 150); body.removeFromLeft (gap);
    meterArea = body;

    // ---------------- bus compressor ----------------
    {
        compOn.setBounds (compArea.getRight() - 64, compArea.getY() + 4, 54, 20);
        auto r = compArea.reduced (12, 0).withTrimmedTop (32).withTrimmedBottom (10);
        auto meters = r.removeFromRight (58);
        grL.setBounds (meters.removeFromLeft (29).withTrimmedBottom (adv ? 150 : 40));
        grR.setBounds (meters.withTrimmedBottom (adv ? 150 : 40));
        r.removeFromRight (6);
        auto knobs = r.removeFromTop (adv ? 140 : 190);
        cThreshold.setBounds (knobs.removeFromLeft (knobs.getWidth() * 4 / 9).reduced (2));
        cMakeup.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2).withTrimmedTop (knobs.getHeight() / 5).reduced (4, 0));
        cMix.setBounds (knobs.withTrimmedTop (knobs.getHeight() / 5).reduced (4, 0));
        r.removeFromTop (6);
        const int segH = adv ? 26 : 32;
        auto row = [&] (juce::Label& l, juce::Component& seg)
        {
            l.setBounds (r.removeFromTop (16));
            seg.setBounds (r.removeFromTop (segH));
            r.removeFromTop (adv ? 6 : 12);
        };
        row (ratioLabel, cRatio);
        row (attackLabel, cAttack);
        row (releaseLabel, cRelease);
        if (adv)
        {
            auto t = r.removeFromBottom (28);
            cAutoGain.setBounds (t.removeFromLeft (t.getWidth() / 2).reduced (2, 0));
            cExtSc.setBounds (t.reduced (2, 0));
            r.removeFromBottom (6);
            grid (r.removeFromTop (juce::jmin (r.getHeight(), 112)), 3, 1, { &cLink, &cHpf, &cLpf });
        }
    }

    // ---------------- maximizer ----------------
    {
        limOn.setBounds (maxArea.getRight() - 64, maxArea.getY() + 4, 54, 20);
        auto r = maxArea.reduced (12, 0).withTrimmedTop (32).withTrimmedBottom (10);
        auto meters = r.removeFromRight (adv ? 58 : 36);
        if (adv) { grLim.setBounds (meters.removeFromLeft (29).withTrimmedBottom (180)); grProt.setBounds (meters.withTrimmedBottom (180)); }
        else grLim.setBounds (meters.withTrimmedBottom (80));
        r.removeFromRight (6);
        mThreshold.setBounds (r.removeFromTop ((int) (r.getHeight() * 0.40f)).reduced (6));
        auto ceilRow = r.removeFromTop (adv ? 118 : 128);
        auto quick = ceilRow.removeFromRight (64);
        mCeiling.setBounds (ceilRow.reduced (8, 2));
        quick = quick.withSizeKeepingCentre (60, 64);
        ceil10.setBounds (quick.removeFromTop (28)); quick.removeFromTop (8);
        ceil03.setBounds (quick.removeFromTop (28));
        if (adv) { truePeakBtn.setBounds (r.removeFromBottom (28).reduced (30, 0)); r.removeFromBottom (6); }
        auto capRow = r.removeFromBottom (16);
        charFast.setBounds (capRow.removeFromLeft (capRow.getWidth() / 2));
        charSmooth.setBounds (capRow);
        mCharacter.setBounds (r.reduced (6, 0));
    }

    // ---------------- soft clip ----------------
    {
        clipOn.setBounds (clipArea.getRight() - 64, clipArea.getY() + 4, 54, 20);
        auto r = clipArea.reduced (10, 0).withTrimmedTop (32).withTrimmedBottom (10);
        grClip.setBounds (r.removeFromBottom (adv ? 150 : 220).reduced (r.getWidth() / 2 - 22, 4));
        if (adv)
        {
            sAmount.setBounds (r.removeFromTop (r.getHeight() * 2 / 5).reduced (4));
            sShape.setBounds (r.removeFromTop (r.getHeight() / 2).reduced (12, 2));
            sHarm.setBounds (r.reduced (12, 2));
        }
        else sAmount.setBounds (r.reduced (4));
    }

    // ---------------- meters + I/O ----------------
    {
        auto r = meterArea.reduced (10, 0).withTrimmedTop (32).withTrimmedBottom (10);
        auto targetRow = r.removeFromBottom (26);
        resetMetersBtn.setBounds (targetRow.removeFromRight (56));
        targetRow.removeFromRight (4);
        if (adv) { toleranceBox.setBounds (targetRow.removeFromRight (78)); targetRow.removeFromRight (4); }
        targetBox.setBounds (targetRow);
        r.removeFromBottom (6);
        auto top = r.removeFromTop (adv ? 300 : r.getHeight());
        auto io = top.removeFromLeft (150);
        auto knobRow = io.removeFromBottom (90);
        inGain.setBounds (knobRow.removeFromLeft (75));
        outGain.setBounds (knobRow);
        inMeter.setBounds (io.removeFromLeft (71));
        io.removeFromLeft (8);
        outMeter.setBounds (io);
        top.removeFromLeft (8);
        readout.setBounds (adv ? top : top.withTrimmedTop (top.getHeight() / 8).withTrimmedBottom (top.getHeight() / 8));
        if (adv)
        {
            r.removeFromTop (6);
            vu.setBounds (r.removeFromTop (64));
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
            auto d = r.removeFromRight (330);
            ditherBits.setBounds (d.removeFromLeft (130)); d.removeFromLeft (8);
            noiseShape.setBounds (d.removeFromLeft (150));
            row = row.withRight (d.getX() - 160);
        }
        warnLabel.setBounds (row.removeFromTop (row.getHeight() / 2));
        infoLabel.setBounds (row);
    }
}

void AurumEditor::Canvas::paint (juce::Graphics& g)
{
    auto& e = ed;
    g.fillAll (colours::background);
    auto h = e.headerArea.toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1d23), 0, 0, colours::background, 0, h.getBottom(), false));
    g.fillRect (h);
    g.setColour (colours::border);
    g.drawHorizontalLine ((int) h.getBottom() - 1, 0.0f, h.getRight());
    g.setColour (colours::gold);
    g.setFont (AurumLookAndFeel::font (26.0f, true));
    g.drawText ("AURUM", 16, 10, 110, 34, juce::Justification::centredLeft);
    g.setColour (colours::text);
    g.setFont (AurumLookAndFeel::font (14.0f));
    g.drawText ("MASTER", 112, 16, 80, 24, juce::Justification::centredLeft);
    g.setColour (colours::goldDim);
    g.fillRect (16.0f, 44.0f, 170.0f, 1.5f);

    AurumLookAndFeel::drawPanel (g, e.compArea.toFloat(), "Bus Compressor", true);
    AurumLookAndFeel::drawPanel (g, e.maxArea.toFloat(), "Maximizer", true);
    AurumLookAndFeel::drawPanel (g, e.clipArea.toFloat(), "Soft Clip", true);
    AurumLookAndFeel::drawPanel (g, e.meterArea.toFloat(), "I/O  &  Loudness", true);
    AurumLookAndFeel::drawPanel (g, e.bottomArea.toFloat(), {}, true);
    // signal-flow arrows between modules
    g.setColour (colours::goldDim);
    for (auto* a : { &e.compArea, &e.maxArea, &e.clipArea })
    {
        const float x = (float) a->getRight() + 1.0f, yy = (float) a->getY() + 14.0f;
        juce::Path arrow; arrow.addTriangle (x, yy - 5.0f, x, yy + 5.0f, x + 8.0f, yy);
        g.fillPath (arrow);
    }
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
    grL.update (eng.takeCompGrL());
    grR.update (eng.takeCompGrR());
    grLim.update (eng.takeLimiterGr());
    grProt.update (eng.takeProtectionGr());
    grClip.update (eng.takeClipDb());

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
    infoLabel.setText (juce::String (sr / 1000.0, 1) + " kHz  |  clip " + juce::String (eng.getOversamplingFactor()) + "x OS  |  latency "
                           + juce::String (eng.getLatencySamples()) + " smp (" + juce::String (1000.0 * eng.getLatencySamples() / sr, 1) + " ms)  |  64-bit",
                       juce::dontSendNotification);
}

} // namespace aurum
