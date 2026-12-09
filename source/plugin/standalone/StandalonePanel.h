// AURUM Master — standalone transport / file / export / session strip
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "OfflineRenderer.h"

namespace aurum
{
class AurumProcessor;

class StandalonePanel : public juce::Component, private juce::Timer
{
public:
    explicit StandalonePanel (AurumProcessor& p);
    ~StandalonePanel() override;
    void resized() override;
    void paint (juce::Graphics&) override;

    void openAudioFile();
    void loadAudioFile (const juce::File& f);
    void showExportDialog();
    void saveSession();
    void openSession();
    bool loadSessionFile (const juce::File& f);

    static constexpr const char* kSessionExtension = ".aurumsession";

private:
    void timerCallback() override;
    void updateTransportButtons();
    static juce::String timeString (double s);

    AurumProcessor& proc;
    juce::TextButton openBtn { "Open Audio" }, playBtn { "Play" }, stopBtn { "Stop" }, loopBtn { "Loop" },
                     abBtn { "A/B: Processed" }, matchBtn { "Match Loudness" }, exportBtn { "Export" },
                     saveSessBtn { "Save Session" }, openSessBtn { "Open Session" }, audioBtn { "Audio Settings" };
    juce::Slider position;
    juce::Label fileLabel, timeLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    OfflineRenderer renderer;
    ExportSettings lastExport;
    bool draggingPosition = false;
    juce::Component::SafePointer<juce::DialogWindow> exportWindow;
};

} // namespace aurum
