// AURUM Master — standalone: offline export (same MasteringEngine as real time)
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "dsp/EngineParams.h"

namespace aurum
{
struct ExportSettings
{
    enum class Format { wav = 0, aiff = 1, flac = 2 };
    Format format = Format::wav;
    int bitDepth = 24;           // 16, 24 or 32 (32 = IEEE float, WAV only)
    double sampleRate = 0.0;     // 0 = same as source
    juce::File destination;
};

class OfflineRenderer : private juce::Thread
{
public:
    OfflineRenderer();
    ~OfflineRenderer() override;

    /** Starts rendering on a background thread. `params` is a snapshot of the current settings;
        monitoring-only controls (solo, difference, constant gain, global bypass) are ignored. */
    bool start (const juce::File& source, const ExportSettings& settings, const mdsp::EngineParams& params,
                std::function<void (bool ok, juce::String message)> onFinished);
    void cancel() { signalThreadShouldExit(); }
    bool isRendering() const { return isThreadRunning(); }
    double getProgress() const noexcept { return progress.load(); }

    /** Renders without a thread (used by tests / command line). Returns an error string or empty. */
    static juce::String render (const juce::File& source, const ExportSettings& settings, const mdsp::EngineParams& params,
                                std::atomic<double>* progress = nullptr, std::function<bool()> shouldAbort = {});

private:
    void run() override;

    juce::File src;
    ExportSettings cfg;
    mdsp::EngineParams params;
    std::function<void (bool, juce::String)> finished;
    std::atomic<double> progress { 0.0 };
};

} // namespace aurum
