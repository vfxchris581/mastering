#include "OfflineRenderer.h"
#include "FilePlayer.h"
#include "dsp/MasteringEngine.h"
#include "dsp/Resampler.h"

namespace aurum
{
OfflineRenderer::OfflineRenderer() : juce::Thread ("AURUM export") {}
OfflineRenderer::~OfflineRenderer() { stopThread (30000); }

bool OfflineRenderer::start (const juce::File& source, const ExportSettings& settings, const mdsp::EngineParams& p,
                             std::function<void (bool, juce::String)> onFinished)
{
    if (isThreadRunning()) return false;
    src = source; cfg = settings; params = p; finished = std::move (onFinished);
    progress.store (0.0);
    startThread (juce::Thread::Priority::normal);
    return true;
}

void OfflineRenderer::run()
{
    const auto err = render (src, cfg, params, &progress, [this] { return threadShouldExit(); });
    auto cb = finished;
    const bool ok = err.isEmpty();
    const auto msg = ok ? "Exported " + cfg.destination.getFullPathName() : err;
    juce::MessageManager::callAsync ([cb, ok, msg] { if (cb) cb (ok, msg); });
}

juce::String OfflineRenderer::render (const juce::File& source, const ExportSettings& s, const mdsp::EngineParams& userParams,
                                      std::atomic<double>* progress, std::function<bool()> shouldAbort)
{
    auto reader = FilePlayer::createReader (source);
    if (reader == nullptr) return "Could not read " + source.getFullPathName();
    const int64_t n = reader->lengthInSamples;
    if (n <= 0) return "The source file is empty.";

    // ---- decode (float file data -> 64-bit) ----
    juce::AudioBuffer<float> tmp ((int) juce::jmin<unsigned int> (2, reader->numChannels), (int) n);
    reader->read (&tmp, 0, (int) n, 0, true, tmp.getNumChannels() > 1);
    std::vector<double> L (tmp.getReadPointer (0), tmp.getReadPointer (0) + n);
    const float* rp = tmp.getReadPointer (tmp.getNumChannels() > 1 ? 1 : 0);
    std::vector<double> R (rp, rp + n);
    tmp.setSize (1, 1);

    // ---- optional sample-rate conversion BEFORE processing, so limiting/true-peak control and
    //      dither happen at the delivery rate ----
    const double srcRate = reader->sampleRate;
    const double outRate = s.sampleRate > 0.0 ? s.sampleRate : srcRate;
    if (std::abs (outRate - srcRate) > 0.5)
    {
        mdsp::SincResampler rs (srcRate, outRate);
        L = rs.process (L.data(), L.size());
        R = rs.process (R.data(), R.size());
    }
    if (progress) progress->store (0.1);

    // ---- render with the shared engine ----
    mdsp::EngineParams p = userParams;
    p.globalBypass = false; p.solo = mdsp::MonitorSolo::off; p.difference = false; p.constantGain = false;
    const int bits = s.bitDepth;
    if (bits == 32) p.ditherBits = mdsp::DitherBits::off;
    else if (p.ditherBits != mdsp::DitherBits::off) p.ditherBits = bits == 16 ? mdsp::DitherBits::bits16 : mdsp::DitherBits::bits24;

    mdsp::MasteringEngine engine;
    constexpr int block = 4096;
    engine.setParams (p);
    engine.prepare (outRate, block);
    engine.setMonitoringEnabled (false);
    engine.reset();
    const int lat = engine.getLatencySamples();
    const size_t total = L.size();
    L.resize (total + (size_t) lat, 0.0);
    R.resize (total + (size_t) lat, 0.0);
    for (size_t pos = 0; pos < L.size(); pos += block)
    {
        if (shouldAbort && shouldAbort()) return "Export cancelled.";
        const int k = (int) std::min<size_t> (block, L.size() - pos);
        engine.process (L.data() + pos, R.data() + pos, k);
        if (progress) progress->store (0.1 + 0.8 * (double) pos / (double) L.size());
    }

    // ---- write ----
    std::unique_ptr<juce::AudioFormat> fmt;
    switch (s.format)
    {
        case ExportSettings::Format::wav:  fmt = std::make_unique<juce::WavAudioFormat>(); break;
        case ExportSettings::Format::aiff: fmt = std::make_unique<juce::AiffAudioFormat>(); break;
        case ExportSettings::Format::flac: fmt = std::make_unique<juce::FlacAudioFormat>(); break;
    }
    if (bits == 32 && s.format != ExportSettings::Format::wav) return "32-bit float export is only available for WAV.";
    s.destination.deleteFile();
    auto stream = s.destination.createOutputStream();
    if (stream == nullptr) return "Cannot write to " + s.destination.getFullPathName();
    std::unique_ptr<juce::AudioFormatWriter> writer (fmt->createWriterFor (stream.get(), outRate, 2, bits, {}, 0));
    if (writer == nullptr) return "The chosen format does not support " + juce::String (bits) + "-bit / " + juce::String (outRate) + " Hz.";
    stream.release(); // owned by the writer now

    const double* outL = L.data() + lat;
    const double* outR = R.data() + lat;
    constexpr int chunk = 8192;
    if (bits == 32)
    {
        std::vector<float> fl (chunk), fr (chunk);
        for (size_t pos = 0; pos < total; pos += chunk)
        {
            const int k = (int) std::min<size_t> (chunk, total - pos);
            for (int i = 0; i < k; ++i) { fl[(size_t) i] = (float) outL[pos + (size_t) i]; fr[(size_t) i] = (float) outR[pos + (size_t) i]; }
            const float* ch[3] = { fl.data(), fr.data(), nullptr };
            if (! writer->write ((const int**) ch, k)) return "Write error.";
        }
    }
    else
    {
        // Integer formats: the engine output is already on the target grid when dither is on.
        // We convert exactly (k / 2^(bits-1) -> left-justified int32) instead of going through a
        // float->int path with a 2^31-1 scale, which would re-quantise and undo the dither.
        const double scale = std::ldexp (1.0, bits - 1);
        const int shift = 32 - bits;
        std::vector<int> il (chunk), ir (chunk);
        auto toInt = [scale, shift] (double x)
        {
            const double q = std::floor (x * scale + 0.5);
            const int k = (int) juce::jlimit (-scale, scale - 1.0, q);
            return (int) ((uint32_t) k << shift);
        };
        for (size_t pos = 0; pos < total; pos += chunk)
        {
            const int k = (int) std::min<size_t> (chunk, total - pos);
            for (int i = 0; i < k; ++i) { il[(size_t) i] = toInt (outL[pos + (size_t) i]); ir[(size_t) i] = toInt (outR[pos + (size_t) i]); }
            const int* ch[3] = { il.data(), ir.data(), nullptr };
            if (! writer->write (ch, k)) return "Write error.";
        }
    }
    writer.reset();
    if (progress) progress->store (1.0);
    return {};
}

} // namespace aurum
