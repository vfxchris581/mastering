// AURUM Master — standalone: in-memory audio file player
//
// Files are decoded and (if needed) converted to the device rate with the high-quality
// sinc resampler on a background thread. The audio thread only ever copies from an
// immutable buffer it accesses under a try-lock: it never blocks, allocates or touches disk.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

namespace aurum
{
class FilePlayer
{
public:
    FilePlayer();
    ~FilePlayer();

    /** Message thread. Re-converts the loaded file if the device rate changed. */
    void prepare (double deviceSampleRate);

    /** Message thread. Decoding happens on a worker; `done` is called on the message thread. */
    void loadAsync (const juce::File& file, std::function<void (bool ok, juce::String error)> done);
    void unload();

    // transport (any thread)
    void play() noexcept { playing.store (isLoaded()); }
    void pause() noexcept { playing.store (false); }
    void stop() noexcept { playing.store (false); position.store (0); }
    bool isPlaying() const noexcept { return playing.load(); }
    void setLooping (bool l) noexcept { looping.store (l); }
    bool isLooping() const noexcept { return looping.load(); }
    void setPositionSeconds (double s) noexcept;
    double getPositionSeconds() const noexcept;
    double getLengthSeconds() const noexcept;

    bool isLoaded() const noexcept { return loaded.load(); }
    bool isBusy() const noexcept { return busy.load(); }
    juce::File getFile() const { return currentFile; }
    double getFileSampleRate() const noexcept { return fileRate; }
    int getFileBitDepth() const noexcept { return fileBits; }
    int getFileNumChannels() const noexcept { return fileChannels; }

    /** Audio thread: renders n samples (silence when stopped / not ready). */
    void render (double* L, double* R, int n) noexcept;

    static juce::String getWildcard() { return "*.wav;*.wave;*.aif;*.aiff;*.flac"; }
    static std::unique_ptr<juce::AudioFormatReader> createReader (const juce::File& f);

private:
    struct Playback { std::vector<float> L, R; double rate = 44100.0; };
    void rebuildPlayback();

    juce::ThreadPool pool { 1 };
    juce::SpinLock swapLock;
    std::unique_ptr<Playback> playback; // guarded by swapLock
    std::vector<float> srcL, srcR;      // original decoded file (worker/message thread only)
    juce::File currentFile;
    double fileRate = 44100.0, deviceRate = 44100.0;
    int fileBits = 0, fileChannels = 0;
    std::atomic<bool> loaded { false }, busy { false }, playing { false }, looping { false };
    std::atomic<int64_t> position { 0 }, length { 0 };
    std::atomic<double> playRate { 44100.0 };
    juce::CriticalSection srcLock;
};

} // namespace aurum
