#include "PresetManager.h"
#include "Parameters.h"

namespace aurum
{
namespace
{
    using Values = std::map<juce::String, float>;
    struct Factory { const char* name; Values values; };

    // Starting points, not "magic settings": every mastering job still needs ears.
    // Choice parameters use their index (lim_mode: 0 Clear, 1 Tight, 2 Punchy, 3 Loud).
    // Choice parameters use their index:
    //   comp_ratio 0=2:1 1=4:1 2=10:1 | comp_attack 0=0.1 1=0.3 2=1 3=3 4=10 5=30 ms | comp_release 0=0.1 1=0.3 2=0.6 3=1.2 s 4=Auto
    const std::vector<Factory>& factoryPresets()
    {
        static const std::vector<Factory> f = {
            { "Init", {} },
            { "Transparent Master", { { pid::compThreshold, -14.0f }, { pid::compRatio, 0 }, { pid::compAttack, 5 }, { pid::compRelease, 4 },
                                      { pid::limThreshold, -4.0f }, { pid::limCeiling, -1.0f }, { pid::limCharacter, 8.0f } } },
            { "Mix Bus Glue", { { pid::compThreshold, -18.0f }, { pid::compRatio, 0 }, { pid::compAttack, 5 }, { pid::compRelease, 4 },
                                { pid::compMakeup, 2.0f }, { pid::limThreshold, -1.0f }, { pid::limCharacter, 7.0f } } },
            { "Punchy Drum Bus", { { pid::compThreshold, -22.0f }, { pid::compRatio, 1 }, { pid::compAttack, 4 }, { pid::compRelease, 0 },
                                   { pid::compMakeup, 4.0f }, { pid::compMix, 60.0f }, { pid::limThreshold, -3.0f }, { pid::limCharacter, 4.0f } } },
            { "Modern Pop Loud", { { pid::compThreshold, -14.0f }, { pid::compRatio, 0 }, { pid::compAttack, 4 }, { pid::compRelease, 4 },
                                   { pid::limThreshold, -9.0f }, { pid::limCharacter, 4.0f }, { pid::clipAmount, 35.0f }, { pid::clipShape, 40.0f } } },
            { "EDM Club", { { pid::compThreshold, -16.0f }, { pid::compRatio, 1 }, { pid::compAttack, 3 }, { pid::compRelease, 0 },
                            { pid::limThreshold, -12.0f }, { pid::limCeiling, -0.3f }, { pid::limCharacter, 2.0f },
                            { pid::clipAmount, 60.0f }, { pid::clipShape, 60.0f }, { pid::clipHarmonics, 20.0f } } },
            { "Hip-Hop Low End", { { pid::compThreshold, -16.0f }, { pid::compRatio, 0 }, { pid::compAttack, 5 }, { pid::compRelease, 1 },
                                   { pid::compScHpf, 90.0f }, { pid::limThreshold, -8.0f }, { pid::limCharacter, 5.0f }, { pid::clipAmount, 25.0f } } },
            { "Acoustic / Jazz", { { pid::compThreshold, -20.0f }, { pid::compRatio, 0 }, { pid::compAttack, 5 }, { pid::compRelease, 3 },
                                   { pid::compMix, 70.0f }, { pid::limThreshold, -3.0f }, { pid::limCharacter, 10.0f } } },
            { "Streaming -1 dBTP", { { pid::limThreshold, -6.0f }, { pid::limCeiling, -1.0f }, { pid::limCharacter, 6.0f }, { pid::truePeak, 1.0f } } },
            { "CD Final 16-bit", { { pid::limThreshold, -6.0f }, { pid::limCeiling, -0.3f }, { pid::limCharacter, 6.0f },
                                   { pid::ditherBits, 1 }, { pid::noiseShape, 3 } } },
        };
        return f;
    }
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s, juce::UndoManager& um) : apvts (s), undo (um) {}

juce::File PresetManager::getUserPresetFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("VFX Audio").getChildFile ("AURUM Master").getChildFile ("Presets");
    if (! dir.exists()) dir.createDirectory();
    return dir;
}

juce::StringArray PresetManager::getFactoryPresetNames() const
{
    juce::StringArray s;
    for (auto& f : factoryPresets()) s.add (f.name);
    return s;
}

juce::StringArray PresetManager::getUserPresetNames() const
{
    juce::StringArray s;
    for (auto& f : getUserPresetFolder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension))
        s.add (f.getFileNameWithoutExtension());
    s.sortNatural();
    return s;
}

juce::StringArray PresetManager::getAllPresetNames() const
{
    auto s = getFactoryPresetNames();
    s.addArray (getUserPresetNames());
    return s;
}

bool PresetManager::isFactoryPreset (const juce::String& name) const { return getFactoryPresetNames().contains (name); }

void PresetManager::applyValues (const Values& values, const juce::String& transactionName)
{
    undo.beginNewTransaction (transactionName);
    for (auto* p : apvts.processor.getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (rp == nullptr) continue;
        // monitoring controls are listening aids, never part of a preset
        const auto id = rp->getParameterID();
        if (id == pid::solo || id == pid::difference || id == pid::constantGain || id == pid::bypass) continue;
        auto it = values.find (id);
        const float norm = it != values.end() ? rp->convertTo0to1 (it->second) : rp->getDefaultValue();
        rp->beginChangeGesture();
        rp->setValueNotifyingHost (norm);
        rp->endChangeGesture();
    }
}

Values PresetManager::captureValues() const
{
    Values v;
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            v[rp->getParameterID()] = rp->convertFrom0to1 (rp->getValue());
    return v;
}

bool PresetManager::loadPreset (const juce::String& name)
{
    for (auto& f : factoryPresets())
        if (name == f.name)
        {
            applyValues (f.values, "Load preset " + name);
            current = name;
            if (onPresetChanged) onPresetChanged();
            return true;
        }
    const auto file = getUserPresetFolder().getChildFile (name + kExtension);
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("AurumPreset")) return false;
    Values v;
    for (auto* e : xml->getChildWithTagNameIterator ("Param"))
        v[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    applyValues (v, "Load preset " + name);
    current = name;
    if (onPresetChanged) onPresetChanged();
    return true;
}

bool PresetManager::savePreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty() || isFactoryPreset (name)) return false;
    juce::XmlElement root ("AurumPreset");
    root.setAttribute ("version", 1);
    for (auto& [id, value] : captureValues())
    {
        if (id == pid::solo || id == pid::difference || id == pid::constantGain || id == pid::bypass) continue;
        auto* e = root.createNewChildElement ("Param");
        e->setAttribute ("id", id);
        e->setAttribute ("value", value);
    }
    const bool ok = root.writeTo (getUserPresetFolder().getChildFile (name + kExtension));
    if (ok) { current = name; if (onPresetChanged) onPresetChanged(); }
    return ok;
}

bool PresetManager::deletePreset (const juce::String& name)
{
    if (isFactoryPreset (name)) return false;
    const bool ok = getUserPresetFolder().getChildFile (name + kExtension).deleteFile();
    if (ok && current == name) { current = "Init"; if (onPresetChanged) onPresetChanged(); }
    return ok;
}

void PresetManager::loadNext (int direction)
{
    const auto all = getAllPresetNames();
    if (all.isEmpty()) return;
    int idx = all.indexOf (current);
    idx = (idx < 0 ? 0 : (idx + direction + all.size()) % all.size());
    loadPreset (all[idx]);
}

} // namespace aurum
