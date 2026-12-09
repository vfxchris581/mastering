// AURUM Master — factory + user presets (XML files), undoable preset recall
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace aurum
{
class PresetManager
{
public:
    static constexpr const char* kExtension = ".aurumpreset";

    PresetManager (juce::AudioProcessorValueTreeState& state, juce::UndoManager& um);

    static juce::File getUserPresetFolder();

    juce::StringArray getFactoryPresetNames() const;
    juce::StringArray getUserPresetNames() const;
    /** Factory names followed by user names (user names are unique among themselves). */
    juce::StringArray getAllPresetNames() const;

    bool loadPreset (const juce::String& name);
    bool savePreset (const juce::String& name);
    bool deletePreset (const juce::String& name);
    bool isFactoryPreset (const juce::String& name) const;
    void loadNext (int direction);

    juce::String getCurrentPresetName() const { return current; }
    void setCurrentPresetName (const juce::String& n) { current = n; }

    /** Applies parameter values (real units) as one undoable transaction; parameters not
        listed return to their defaults. */
    void applyValues (const std::map<juce::String, float>& values, const juce::String& transactionName);

    std::function<void()> onPresetChanged;

private:
    std::map<juce::String, float> captureValues() const;

    juce::AudioProcessorValueTreeState& apvts;
    juce::UndoManager& undo;
    juce::String current { "Init" };
};

} // namespace aurum
