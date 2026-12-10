// AURUM Master — headless editor snapshot + export round-trip check (developer tool)
//
//   AurumUiCheck <outputDir>
// Writes editor screenshots (plug-in Easy/Advanced, standalone Easy/Advanced) after running
// programme material through the processor, then exports a file with the real OfflineRenderer
// and re-reads it to validate format, length, bit depth, dither grid and ceiling.
#include <juce_audio_utils/juce_audio_utils.h>
#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"
#include "plugin/standalone/OfflineRenderer.h"

using namespace aurum;

static void feed (AurumProcessor& p, double fs, double seconds)
{
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    juce::Random rng (3);
    const int total = (int) (seconds * fs);
    for (int pos = 0; pos < total; pos += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double t = (pos + i) / fs, tb = std::fmod (t, 0.5);
            const float kick = (float) (0.8 * std::sin (2 * juce::MathConstants<double>::pi * (50 * tb + 3 * (1 - std::exp (-tb * 40)))) * std::exp (-tb * 8));
            const float pad = (float) (0.15 * std::sin (2 * juce::MathConstants<double>::pi * 220 * t));
            const float hat = (float) (0.08 * std::exp (-std::fmod (t, 0.125) * 70) * (rng.nextFloat() * 2 - 1));
            buf.setSample (0, i, kick + pad + hat);
            buf.setSample (1, i, kick + 0.8f * pad - hat);
        }
        p.processBlock (buf, midi);
    }
}

static bool snapshot (bool standalone, bool advanced, const juce::File& out)
{
    juce::AudioProcessor::setTypeOfNextNewPlugin (standalone ? juce::AudioProcessor::wrapperType_Standalone
                                                             : juce::AudioProcessor::wrapperType_VST3);
    auto proc = std::make_unique<AurumProcessor>();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    proc->prepareToPlay (48000.0, 512);
    proc->getPresetManager().loadPreset ("Modern Pop Loud");
    proc->getUiState().setProperty ("advanced", advanced, nullptr);
    feed (*proc, 48000.0, 20.0);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
    ed->setSize (AurumEditor::kDesignW, AurumEditor::kDesignH + (standalone ? AurumEditor::kStandaloneH : 0));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300); // let meter timers run
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream os (out);
    const bool ok = os.openedOk() && juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("%s snapshot %s (%dx%d)\n", ok ? "wrote" : "FAILED", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    ed.reset();
    return ok;
}

static bool exportRoundTrip (const juce::File& dir)
{
    // 1) write a 44.1 kHz/24-bit test source
    const double fs = 44100.0;
    const int n = (int) (fs * 6);
    juce::AudioBuffer<float> src (2, n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs, tb = std::fmod (t, 0.5);
        const float v = (float) (0.7 * std::sin (2 * juce::MathConstants<double>::pi * (50 * tb + 3 * (1 - std::exp (-tb * 40)))) * std::exp (-tb * 8)
                                 + 0.2 * std::sin (2 * juce::MathConstants<double>::pi * 1000 * t));
        src.setSample (0, i, v); src.setSample (1, i, v * 0.9f);
    }
    auto srcFile = dir.getChildFile ("roundtrip_source.wav");
    srcFile.deleteFile();
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (srcFile.createOutputStream().release(), fs, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (src, 0, n);
    }
    bool allOk = true;
    struct Case { ExportSettings::Format f; int bits; double rate; const char* ext; };
    for (auto c : { Case { ExportSettings::Format::wav, 16, 0.0, ".wav" }, Case { ExportSettings::Format::aiff, 24, 48000.0, ".aiff" },
                    Case { ExportSettings::Format::flac, 24, 96000.0, ".flac" }, Case { ExportSettings::Format::wav, 32, 0.0, "_f32.wav" } })
    {
        ExportSettings s; s.format = c.f; s.bitDepth = c.bits; s.sampleRate = c.rate;
        s.destination = dir.getChildFile (juce::String ("roundtrip_out_") + juce::String (c.bits) + c.ext);
        mdsp::EngineParams p; p.limThresholdDb = -11; p.limCeilingDb = -1.0; p.limCharacter = 4; p.clipAmountPct = 30;
        p.ditherBits = mdsp::DitherBits::bits16; p.noiseShape = mdsp::NoiseShape::ultra;
        p.constantGain = true; p.solo = mdsp::MonitorSolo::side; // must be ignored by export
        const auto err = OfflineRenderer::render (srcFile, s, p);
        auto reader = FilePlayer::createReader (s.destination);
        bool ok = err.isEmpty() && reader != nullptr;
        juce::String detail = err;
        if (ok)
        {
            const double outRate = c.rate > 0 ? c.rate : fs;
            const auto expectLen = (juce::int64) std::ceil (n * outRate / fs);
            juce::AudioBuffer<float> b (2, (int) reader->lengthInSamples);
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            float pk = b.getMagnitude (0, b.getNumSamples());
            bool onGrid = true;
            if (c.bits == 16)
                for (int i = 0; i < b.getNumSamples() && onGrid; ++i) { const double k = b.getSample (0, i) * 32768.0; onGrid = std::abs (k - std::round (k)) < 1e-6; }
            // side solo must NOT be in the export: L and R must be correlated programme, not L == R side signal
            double lr = 0, ll = 0, rr = 0;
            for (int i = 0; i < b.getNumSamples(); ++i) { lr += b.getSample (0, i) * b.getSample (1, i); ll += b.getSample (0, i) * b.getSample (0, i); rr += b.getSample (1, i) * b.getSample (1, i); }
            const double corr = lr / std::sqrt (ll * rr + 1e-30);
            ok = reader->sampleRate == outRate && (int) reader->bitsPerSample == c.bits && reader->lengthInSamples == expectLen
                 && pk <= juce::Decibels::decibelsToGain (-1.0f) * 1.0002f && onGrid && corr > 0.9;
            detail << juce::String (reader->sampleRate) << " Hz, " << (int) reader->bitsPerSample << "-bit, " << reader->lengthInSamples
                   << " samples (expected " << expectLen << "), peak " << juce::String (juce::Decibels::gainToDecibels (pk), 3)
                   << " dBFS, on 16-bit grid: " << (onGrid ? "yes" : "no") << ", L/R corr " << juce::String (corr, 3);
        }
        std::printf ("[%s] export %s: %s\n", ok ? "PASS" : "FAIL", s.destination.getFileName().toRawUTF8(), detail.toRawUTF8());
        allOk &= ok;
    }
    return allOk;
}

static bool stateRoundTrip()
{
    AurumProcessor a;
    a.getPresetManager().loadPreset ("EDM Club");
    if (auto* prm = a.getState().getParameter (pid::compThreshold)) prm->setValueNotifyingHost (prm->convertTo0to1 (-23.5f));
    juce::MemoryBlock mb;
    a.getStateInformation (mb);
    AurumProcessor b;
    b.setStateInformation (mb.getData(), (int) mb.getSize());
    const auto pa = a.getEngineParams(), pb = b.getEngineParams();
    const bool ok = std::abs (pa.compThresholdDb - pb.compThresholdDb) < 1e-3 && pa.compRatioIndex == pb.compRatioIndex
                    && std::abs (pa.limCharacter - pb.limCharacter) < 1e-3 && std::abs (pa.limThresholdDb - pb.limThresholdDb) < 1e-3
                    && std::abs (pa.clipAmountPct - pb.clipAmountPct) < 1e-3 && b.getPresetManager().getCurrentPresetName() == "EDM Club";
    std::printf ("[%s] plug-in state save/restore (comp thr %.2f/%.2f, character %.2f/%.2f, clip %.1f/%.1f, preset '%s')\n", ok ? "PASS" : "FAIL",
                 pa.compThresholdDb, pb.compThresholdDb, pa.limCharacter, pb.limCharacter, pa.clipAmountPct, pb.clipAmountPct,
                 b.getPresetManager().getCurrentPresetName().toRawUTF8());
    // undo / redo
    a.getUndoManager().beginNewTransaction();
    auto* thr = a.getState().getParameter (pid::compThreshold);
    const float before = thr->convertFrom0to1 (thr->getValue());
    thr->setValueNotifyingHost (thr->convertTo0to1 (-30.0f));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200); // let the APVTS flush to its ValueTree
    a.getUndoManager().beginNewTransaction();
    a.getUndoManager().undo();
    const float afterUndo = thr->convertFrom0to1 (thr->getValue());
    a.getUndoManager().redo();
    const float afterRedo = thr->convertFrom0to1 (thr->getValue());
    const bool ok2 = std::abs (afterUndo - before) < 0.01f && std::abs (afterRedo + 30.0f) < 0.01f;
    std::printf ("[%s] undo/redo (threshold %.1f -> -30 -> undo %.1f -> redo %.1f)\n", ok2 ? "PASS" : "FAIL", before, afterUndo, afterRedo);
    return ok && ok2;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    dir.createDirectory();
    bool ok = true;
    ok &= snapshot (false, false, dir.getChildFile ("plugin_easy.png"));
    ok &= snapshot (false, true, dir.getChildFile ("plugin_advanced.png"));
    ok &= snapshot (true, false, dir.getChildFile ("standalone_easy.png"));
    ok &= snapshot (true, true, dir.getChildFile ("standalone_advanced.png"));
    ok &= exportRoundTrip (dir);
    ok &= stateRoundTrip();
    std::printf ("%s\n", ok ? "UI CHECK PASSED" : "UI CHECK FAILED");
    return ok ? 0 : 1;
}
