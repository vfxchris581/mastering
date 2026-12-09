#include "FilePlayer.h"
#include "dsp/Resampler.h"

namespace aurum
{
FilePlayer::FilePlayer() = default;

FilePlayer::~FilePlayer()
{
    pool.removeAllJobs (true, 10000);
}

std::unique_ptr<juce::AudioFormatReader> FilePlayer::createReader (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    return std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (f));
}

void FilePlayer::prepare (double sr)
{
    if (std::abs (sr - deviceRate) < 0.5 && (! loaded.load() || std::abs (playRate.load() - sr) < 0.5)) { deviceRate = sr; return; }
    deviceRate = sr;
    if (! srcL.empty())
    {
        busy.store (true);
        pool.addJob (std::function<juce::ThreadPoolJob::JobStatus()> ([this] { rebuildPlayback(); busy.store (false); return juce::ThreadPoolJob::jobHasFinished; }));
    }
}

void FilePlayer::rebuildPlayback()
{
    juce::ScopedLock sl (srcLock);
    auto pb = std::make_unique<Playback>();
    pb->rate = deviceRate;
    if (std::abs (fileRate - deviceRate) < 0.5)
    {
        pb->L = srcL; pb->R = srcR;
    }
    else
    {
        mdsp::SincResampler rs (fileRate, deviceRate);
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto& src = ch == 0 ? srcL : srcR;
            std::vector<double> d (src.begin(), src.end());
            const auto out = rs.process (d.data(), d.size());
            auto& dst = ch == 0 ? pb->L : pb->R;
            dst.assign (out.begin(), out.end());
        }
    }
    const double oldRate = playRate.load();
    const double posSec = (double) position.load() / std::max (1.0, oldRate);
    std::unique_ptr<Playback> old;
    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        length.store ((int64_t) pb->L.size());
        playRate.store (pb->rate);
        position.store (juce::jlimit<int64_t> (0, (int64_t) pb->L.size(), (int64_t) (posSec * pb->rate)));
        old = std::move (playback);
        playback = std::move (pb);
    }
    loaded.store (true);
    // `old` is released here, on the worker thread
}

void FilePlayer::loadAsync (const juce::File& file, std::function<void (bool, juce::String)> done)
{
    playing.store (false);
    busy.store (true);
    pool.addJob (std::function<juce::ThreadPoolJob::JobStatus()> ([this, file, done]
    {
        juce::String err;
        bool ok = false;
        if (auto reader = createReader (file))
        {
            const auto n = reader->lengthInSamples;
            if (n <= 0 || n > (int64_t) std::numeric_limits<int>::max())
                err = "The file is empty or too long.";
            else
            {
                juce::AudioBuffer<float> tmp ((int) juce::jmin<unsigned int> (2, reader->numChannels), (int) n);
                reader->read (&tmp, 0, (int) n, 0, true, tmp.getNumChannels() > 1);
                {
                    juce::ScopedLock sl (srcLock);
                    srcL.assign (tmp.getReadPointer (0), tmp.getReadPointer (0) + n);
                    const float* r = tmp.getReadPointer (tmp.getNumChannels() > 1 ? 1 : 0);
                    srcR.assign (r, r + n);
                    fileRate = reader->sampleRate;
                    fileBits = (int) reader->bitsPerSample;
                    fileChannels = (int) reader->numChannels;
                    currentFile = file;
                }
                position.store (0);
                rebuildPlayback();
                ok = true;
            }
        }
        else err = "Unsupported or unreadable audio file.";
        busy.store (false);
        juce::MessageManager::callAsync ([done, ok, err] { if (done) done (ok, err); });
        return juce::ThreadPoolJob::jobHasFinished;
    }));
}

void FilePlayer::unload()
{
    playing.store (false);
    loaded.store (false);
    std::unique_ptr<Playback> old;
    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        old = std::move (playback);
        length.store (0);
        position.store (0);
    }
    juce::ScopedLock sl (srcLock);
    srcL.clear(); srcR.clear();
    currentFile = juce::File();
}

void FilePlayer::setPositionSeconds (double s) noexcept
{
    position.store (juce::jlimit<int64_t> (0, length.load(), (int64_t) (s * playRate.load())));
}

double FilePlayer::getPositionSeconds() const noexcept { return (double) position.load() / playRate.load(); }
double FilePlayer::getLengthSeconds() const noexcept { return (double) length.load() / playRate.load(); }

void FilePlayer::render (double* L, double* R, int n) noexcept
{
    const juce::SpinLock::ScopedTryLockType lock (swapLock);
    if (! lock.isLocked() || playback == nullptr || ! playing.load())
    {
        std::fill (L, L + n, 0.0); std::fill (R, R + n, 0.0);
        return;
    }
    const auto& pb = *playback;
    const int64_t len = (int64_t) pb.L.size();
    int64_t pos = position.load();
    for (int i = 0; i < n; ++i)
    {
        if (pos >= len)
        {
            if (looping.load() && len > 0) pos = 0;
            else
            {
                std::fill (L + i, L + n, 0.0); std::fill (R + i, R + n, 0.0);
                playing.store (false);
                pos = 0;
                break;
            }
        }
        L[i] = pb.L[(size_t) pos];
        R[i] = pb.R[(size_t) pos];
        ++pos;
    }
    position.store (pos);
}

} // namespace aurum
