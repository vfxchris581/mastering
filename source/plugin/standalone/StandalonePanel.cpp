#include "StandalonePanel.h"
#include "../PluginProcessor.h"
#include "../ui/AurumLookAndFeel.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace aurum
{
namespace
{
/** Modal-less export options dialog with progress. */
class ExportComponent : public juce::Component, private juce::Timer
{
public:
    ExportComponent (AurumProcessor& p, OfflineRenderer& r, ExportSettings& last)
        : proc (p), renderer (r), settings (last)
    {
        format.addItemList ({ "WAV", "AIFF", "FLAC" }, 1);
        bits.addItemList ({ "16-bit", "24-bit", "32-bit float (WAV)" }, 1);
        rate.addItemList ({ "Same as source", "44.1 kHz", "48 kHz", "88.2 kHz", "96 kHz", "176.4 kHz", "192 kHz" }, 1);
        format.setSelectedId ((int) settings.format + 1, juce::dontSendNotification);
        bits.setSelectedId (settings.bitDepth == 16 ? 1 : (settings.bitDepth == 24 ? 2 : 3), juce::dontSendNotification);
        static const double rates[] = { 0.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
        for (int i = 0; i < 7; ++i) if (std::abs (rates[i] - settings.sampleRate) < 1.0) rate.setSelectedId (i + 1, juce::dontSendNotification);
        if (rate.getSelectedId() == 0) rate.setSelectedId (1, juce::dontSendNotification);
        for (auto* c : { &format, &bits, &rate }) { addAndMakeVisible (c); c->onChange = [this] { validate(); }; }
        addAndMakeVisible (go); addAndMakeVisible (cancel); addAndMakeVisible (progressBar); addAndMakeVisible (info);
        info.setJustificationType (juce::Justification::topLeft);
        info.setFont (AurumLookAndFeel::font (12.0f));
        go.onClick = [this] { choose(); };
        cancel.onClick = [this]
        {
            if (renderer.isRendering()) renderer.cancel();
            else if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0);
        };
        validate();
        setSize (440, 260);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        g.setColour (colours::textDim);
        g.setFont (AurumLookAndFeel::font (12.0f, true));
        g.drawText ("FORMAT", 16, 14, 120, 18, juce::Justification::centredLeft);
        g.drawText ("BIT DEPTH", 16, 48, 120, 18, juce::Justification::centredLeft);
        g.drawText ("SAMPLE RATE", 16, 82, 120, 18, juce::Justification::centredLeft);
    }
    void resized() override
    {
        format.setBounds (140, 10, 280, 26);
        bits.setBounds (140, 44, 280, 26);
        rate.setBounds (140, 78, 280, 26);
        info.setBounds (16, 110, 408, 64);
        progressBar.setBounds (16, 180, 408, 20);
        go.setBounds (210, 214, 120, 30);
        cancel.setBounds (340, 214, 80, 30);
    }

private:
    void validate()
    {
        if (format.getSelectedId() != 1 && bits.getSelectedId() == 3) bits.setSelectedId (2, juce::dontSendNotification);
        const auto p = proc.getEngineParams();
        const bool ditherOn = p.ditherBits != mdsp::DitherBits::off;
        const int b = bits.getSelectedId() == 1 ? 16 : (bits.getSelectedId() == 2 ? 24 : 32);
        static const char* shapes[] = { "no noise shaping", "flat noise shaping", "normal noise shaping", "ultra noise shaping" };
        juce::String t = "Rendered offline with the same engine you hear (monitoring controls are ignored).\n";
        if (b == 32) t << "32-bit float: no word-length reduction, no dither.";
        else if (ditherOn) t << "Dither: TPDF to " << b << "-bit with " << shapes[(int) p.noiseShape] << ".";
        else t << "Dither is OFF: samples are rounded to " << b << "-bit (enable dither for final delivery).";
        info.setText (t, juce::dontSendNotification);
    }

    void choose()
    {
        static const double rates[] = { 0.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
        settings.format = (ExportSettings::Format) (format.getSelectedId() - 1);
        settings.bitDepth = bits.getSelectedId() == 1 ? 16 : (bits.getSelectedId() == 2 ? 24 : 32);
        settings.sampleRate = rates[juce::jlimit (0, 6, rate.getSelectedId() - 1)];
        static const char* ext[] = { ".wav", ".aiff", ".flac" };
        const auto srcFile = proc.getFilePlayer().getFile();
        auto suggested = srcFile.getSiblingFile (srcFile.getFileNameWithoutExtension() + " (AURUM master)" + ext[(int) settings.format]);
        chooser = std::make_unique<juce::FileChooser> ("Export mastered audio", suggested, juce::String ("*") + ext[(int) settings.format]);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, srcFile] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            settings.destination = f.withFileExtension (juce::File::createLegalFileName (f.getFileExtension()).isEmpty()
                                                            ? juce::String (".wav") : f.getFileExtension());
            go.setEnabled (false);
            juce::Component::SafePointer<ExportComponent> safe (this);
            renderer.start (srcFile, settings, proc.getEngineParams(), [safe] (bool ok, juce::String msg)
            {
                if (safe == nullptr) return;
                safe->go.setEnabled (true);
                safe->info.setText (msg, juce::dontSendNotification);
                if (ok) safe->cancel.setButtonText ("Close");
            });
            startTimerHz (15);
        });
    }

    void timerCallback() override
    {
        progress = renderer.getProgress();
        if (! renderer.isRendering() && progress >= 1.0) stopTimer();
    }

    AurumProcessor& proc;
    OfflineRenderer& renderer;
    ExportSettings& settings;
    juce::ComboBox format, bits, rate;
    juce::TextButton go { "Export..." }, cancel { "Cancel" };
    double progress = 0.0;
    juce::ProgressBar progressBar { progress };
    juce::Label info;
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace

// ------------------------------------------------------------------------------------------

StandalonePanel::StandalonePanel (AurumProcessor& p) : proc (p)
{
    for (auto* b : { &openBtn, &playBtn, &stopBtn, &loopBtn, &abBtn, &matchBtn, &exportBtn, &saveSessBtn, &openSessBtn, &audioBtn })
        addAndMakeVisible (b);
    loopBtn.setClickingTogglesState (true);
    abBtn.setClickingTogglesState (true);
    matchBtn.setClickingTogglesState (true);
    abBtn.setColour (juce::TextButton::buttonOnColourId, colours::teal);
    matchBtn.setColour (juce::TextButton::buttonOnColourId, colours::teal);

    openBtn.onClick = [this] { openAudioFile(); };
    playBtn.onClick = [this]
    {
        auto& fp = proc.getFilePlayer();
        if (fp.isPlaying()) fp.pause(); else fp.play();
        updateTransportButtons();
    };
    stopBtn.onClick = [this] { proc.getFilePlayer().stop(); updateTransportButtons(); };
    loopBtn.onClick = [this] { proc.getFilePlayer().setLooping (loopBtn.getToggleState()); };
    // A/B = latency-compensated global bypass; Match Loudness = constant-gain monitoring
    abBtn.onClick = [this]
    {
        if (auto* prm = proc.getState().getParameter (pid::bypass)) prm->setValueNotifyingHost (abBtn.getToggleState() ? 1.0f : 0.0f);
    };
    matchBtn.onClick = [this]
    {
        if (auto* prm = proc.getState().getParameter (pid::constantGain)) prm->setValueNotifyingHost (matchBtn.getToggleState() ? 1.0f : 0.0f);
    };
    exportBtn.onClick = [this] { showExportDialog(); };
    saveSessBtn.onClick = [this] { saveSession(); };
    openSessBtn.onClick = [this] { openSession(); };
    audioBtn.onClick = []
    {
       #if JucePlugin_Build_Standalone
        if (auto* holder = juce::StandalonePluginHolder::getInstance()) holder->showAudioSettingsDialog();
       #endif
    };
    abBtn.setTooltip ("Compare processed and original audio (latency compensated). Use with Match Loudness for a fair comparison.");
    matchBtn.setTooltip ("Constant-gain monitoring: matches the processed loudness to the original while listening.");

    position.setSliderStyle (juce::Slider::LinearHorizontal);
    position.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    position.setRange (0.0, 1.0);
    position.onDragStart = [this] { draggingPosition = true; };
    position.onDragEnd = [this]
    {
        draggingPosition = false;
        proc.getFilePlayer().setPositionSeconds (position.getValue() * proc.getFilePlayer().getLengthSeconds());
    };
    addAndMakeVisible (position);
    fileLabel.setFont (AurumLookAndFeel::font (12.0f, true));
    fileLabel.setColour (juce::Label::textColourId, colours::text);
    timeLabel.setFont (AurumLookAndFeel::font (12.0f));
    timeLabel.setColour (juce::Label::textColourId, colours::textDim);
    timeLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (fileLabel);
    addAndMakeVisible (timeLabel);
    lastExport.bitDepth = 24;
    updateTransportButtons();
    startTimerHz (20);
}

StandalonePanel::~StandalonePanel()
{
    if (exportWindow != nullptr) exportWindow->exitModalState (0);
}

void StandalonePanel::paint (juce::Graphics& g)
{
    AurumLookAndFeel::drawPanel (g, getLocalBounds().toFloat(), {});
}

void StandalonePanel::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    auto row1 = r.removeFromTop (28);
    r.removeFromTop (4);
    auto row2 = r;
    auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int w) { c.setBounds (row.removeFromLeft (w)); row.removeFromLeft (6); };
    place (row1, openBtn, 100);
    place (row1, playBtn, 64);
    place (row1, stopBtn, 56);
    place (row1, loopBtn, 56);
    place (row1, abBtn, 130);
    place (row1, matchBtn, 124);
    audioBtn.setBounds (row1.removeFromRight (116)); row1.removeFromRight (6);
    exportBtn.setBounds (row1.removeFromRight (76)); row1.removeFromRight (6);
    openSessBtn.setBounds (row1.removeFromRight (108)); row1.removeFromRight (6);
    saveSessBtn.setBounds (row1.removeFromRight (104));
    fileLabel.setBounds (row2.removeFromLeft (300));
    timeLabel.setBounds (row2.removeFromRight (130));
    position.setBounds (row2.reduced (6, 0));
}

juce::String StandalonePanel::timeString (double s)
{
    const int m = (int) (s / 60.0);
    return juce::String (m) + ":" + juce::String (s - m * 60.0, 1).paddedLeft ('0', 4);
}

void StandalonePanel::updateTransportButtons()
{
    auto& fp = proc.getFilePlayer();
    playBtn.setButtonText (fp.isPlaying() ? "Pause" : "Play");
    const bool has = fp.isLoaded();
    for (auto* b : { &playBtn, &stopBtn, &exportBtn }) b->setEnabled (has && ! fp.isBusy());
}

void StandalonePanel::timerCallback()
{
    auto& fp = proc.getFilePlayer();
    updateTransportButtons();
    const double len = fp.getLengthSeconds();
    if (! draggingPosition && len > 0.0) position.setValue (fp.getPositionSeconds() / len, juce::dontSendNotification);
    timeLabel.setText (timeString (fp.getPositionSeconds()) + " / " + timeString (len), juce::dontSendNotification);
    juce::String name = fp.isBusy() ? "Loading..." : (fp.isLoaded() ? fp.getFile().getFileName() : "No file - live input");
    if (fp.isLoaded() && ! fp.isBusy())
        name << "   " << juce::String (fp.getFileSampleRate() / 1000.0, 1) << " kHz / " << fp.getFileBitDepth() << "-bit";
    fileLabel.setText (name, juce::dontSendNotification);
    const auto params = proc.getEngineParams();
    abBtn.setToggleState (params.globalBypass, juce::dontSendNotification);
    abBtn.setButtonText (params.globalBypass ? "A/B: Original" : "A/B: Processed");
    matchBtn.setToggleState (params.constantGain, juce::dontSendNotification);
}

void StandalonePanel::openAudioFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Open audio file", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   FilePlayer::getWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadAudioFile (fc.getResult()); });
}

void StandalonePanel::loadAudioFile (const juce::File& f)
{
    juce::Component::SafePointer<StandalonePanel> safe (this);
    proc.getFilePlayer().loadAsync (f, [safe] (bool ok, juce::String err)
    {
        if (safe == nullptr) return;
        if (! ok) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Open audio file", err);
        safe->proc.getEngine().outputLoudness().requestReset();
        safe->proc.getEngine().inputLoudness().requestReset();
        safe->updateTransportButtons();
    });
}

void StandalonePanel::showExportDialog()
{
    if (! proc.getFilePlayer().isLoaded()) return;
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new ExportComponent (proc, renderer, lastExport));
    o.dialogTitle = "Export Master";
    o.dialogBackgroundColour = colours::panel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    exportWindow = o.launchAsync();
}

void StandalonePanel::saveSession()
{
    chooser = std::make_unique<juce::FileChooser> ("Save mastering session",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                   juce::String ("*") + kSessionExtension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        f = f.withFileExtension (kSessionExtension);
        juce::XmlElement root ("AurumSession");
        root.setAttribute ("version", 1);
        root.setAttribute ("audioFile", proc.getFilePlayer().getFile().getFullPathName());
        root.setAttribute ("position", proc.getFilePlayer().getPositionSeconds());
        root.setAttribute ("preset", proc.getPresetManager().getCurrentPresetName());
        auto* ex = root.createNewChildElement ("Export");
        ex->setAttribute ("format", (int) lastExport.format);
        ex->setAttribute ("bits", lastExport.bitDepth);
        ex->setAttribute ("rate", lastExport.sampleRate);
        if (auto xml = proc.getState().copyState().createXml()) root.addChildElement (xml.release());
        if (! root.writeTo (f))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Save session", "Could not write " + f.getFullPathName());
    });
}

void StandalonePanel::openSession()
{
    chooser = std::make_unique<juce::FileChooser> ("Open mastering session",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                   juce::String ("*") + kSessionExtension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        if (fc.getResult().existsAsFile() && ! loadSessionFile (fc.getResult()))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Open session", "Not a valid AURUM session file.");
    });
}

bool StandalonePanel::loadSessionFile (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("AurumSession")) return false;
    if (auto* state = xml->getChildByName (proc.getState().state.getType()))
    {
        proc.getUndoManager().beginNewTransaction ("Open session");
        proc.getState().replaceState (juce::ValueTree::fromXml (*state));
        proc.getUndoManager().clearUndoHistory();
    }
    proc.getPresetManager().setCurrentPresetName (xml->getStringAttribute ("preset", "Session"));
    if (auto* ex = xml->getChildByName ("Export"))
    {
        lastExport.format = (ExportSettings::Format) juce::jlimit (0, 2, ex->getIntAttribute ("format"));
        lastExport.bitDepth = ex->getIntAttribute ("bits", 24);
        lastExport.sampleRate = ex->getDoubleAttribute ("rate", 0.0);
    }
    const juce::File audio (xml->getStringAttribute ("audioFile"));
    if (audio.existsAsFile())
    {
        const double pos = xml->getDoubleAttribute ("position");
        juce::Component::SafePointer<StandalonePanel> safe (this);
        proc.getFilePlayer().loadAsync (audio, [safe, pos] (bool ok, juce::String)
        {
            if (safe != nullptr && ok) safe->proc.getFilePlayer().setPositionSeconds (pos);
        });
    }
    else if (xml->getStringAttribute ("audioFile").isNotEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Open session",
                                                "The session's audio file was not found:\n" + audio.getFullPathName());
    return true;
}

} // namespace aurum
