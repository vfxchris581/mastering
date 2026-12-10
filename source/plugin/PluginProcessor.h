// AURUM Master — audio processor (VST3 + standalone share this class and the DSP engine)
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Parameters.h"
#include "PresetManager.h"
#include "dsp/MasteringEngine.h"
#include "standalone/FilePlayer.h"

namespace aurum
{
class AurumProcessor : public juce::AudioProcessor
{
public:
    AurumProcessor();
    ~AurumProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- shared objects ----
    juce::AudioProcessorValueTreeState& getState() noexcept { return apvts; }
    juce::UndoManager& getUndoManager() noexcept { return undoManager; }
    mdsp::MasteringEngine& getEngine() noexcept { return engine; }
    PresetManager& getPresetManager() noexcept { return presets; }
    FilePlayer& getFilePlayer() noexcept { return player; }
    bool isStandalone() const noexcept { return wrapperType == wrapperType_Standalone; }
    /** Snapshot of the current parameters (used for offline export). */
    mdsp::EngineParams getEngineParams() const noexcept { return bridge.read(); }
    double getCurrentSampleRate() const noexcept { return currentRate.load(); }

    /** Non-parameter UI state persisted with the session (view mode, loudness target ...). */
    juce::ValueTree getUiState() { return apvts.state.getOrCreateChildWithName ("UI", nullptr); }

private:
    template <typename T> void processAny (juce::AudioBuffer<T>& buffer);

    juce::UndoManager undoManager { 30000, 30 };
    juce::AudioProcessorValueTreeState apvts;
    ParameterBridge bridge;
    PresetManager presets;
    mdsp::MasteringEngine engine;
    FilePlayer player;
    std::vector<double> bufL, bufR, keyL, keyR;
    int maxBlock = 512;
    std::atomic<double> currentRate { 44100.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AurumProcessor)
};

} // namespace aurum
