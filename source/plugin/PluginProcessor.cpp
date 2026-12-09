#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace aurum
{
AurumProcessor::AurumProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "AURUM", createParameterLayout()),
      bridge (apvts),
      presets (apvts, undoManager)
{
    engine.prepare (44100.0, 512);
    setLatencySamples (engine.getLatencySamples());
}

AurumProcessor::~AurumProcessor() = default;

bool AurumProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Stereo in / stereo out. (A mono-in/stereo-out layout is also accepted: the mono input
    // is processed as dual-mono.)
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

void AurumProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (32, samplesPerBlock);
    currentRate.store (sampleRate);
    // All allocation happens here, never on the audio thread.
    bufL.assign ((size_t) maxBlock, 0.0);
    bufR.assign ((size_t) maxBlock, 0.0);
    engine.setParams (bridge.read());
    engine.prepare (sampleRate, maxBlock);
    engine.setMonitoringEnabled (true);
    setLatencySamples (engine.getLatencySamples());
    player.prepare (sampleRate);
}

template <typename T>
void AurumProcessor::processAny (juce::AudioBuffer<T>& buffer)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    if (buffer.getNumChannels() < 2 || numSamples == 0) return;

    engine.setParams (bridge.read());

    T* outL = buffer.getWritePointer (0);
    T* outR = buffer.getWritePointer (1);
    const bool fromFile = isStandalone() && player.isLoaded();

    int pos = 0;
    while (pos < numSamples)
    {
        const int n = juce::jmin (maxBlock, numSamples - pos);
        double* l = bufL.data();
        double* r = bufR.data();
        if (fromFile)
        {
            player.render (l, r, n);
        }
        else
        {
            for (int i = 0; i < n; ++i) l[i] = (double) outL[pos + i];
            if (numIn >= 2) for (int i = 0; i < n; ++i) r[i] = (double) outR[pos + i];
            else std::copy (l, l + n, r);
        }
        engine.process (l, r, n);
        for (int i = 0; i < n; ++i) { outL[pos + i] = (T) l[i]; outR[pos + i] = (T) r[i]; }
        pos += n;
    }
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, numSamples);
}

void AurumProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { processAny (buffer); }
void AurumProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) { processAny (buffer); }

juce::AudioProcessorEditor* AurumProcessor::createEditor() { return new AurumEditor (*this); }

void AurumProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    state.setProperty ("presetName", presets.getCurrentPresetName(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void AurumProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            presets.setCurrentPresetName (tree.getProperty ("presetName", "Init").toString());
            apvts.replaceState (tree);
            undoManager.clearUndoHistory();
        }
    }
}

} // namespace aurum

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new aurum::AurumProcessor(); }
