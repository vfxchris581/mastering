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
    const std::vector<Factory>& factoryPresets()
    {
        static const std::vector<Factory> f = {
            { "Init", {} },
            { "Transparent -14 LUFS", { { pid::limMode, 0 }, { pid::limInput, 4.0f }, { pid::limCeiling, -1.0f },
                                        { pid::compRatio, 1.4f }, { pid::compThreshold, -18.0f }, { pid::compAttack, 30.0f } } },
            { "Gentle Acoustic / Jazz", { { pid::limMode, 0 }, { pid::limInput, 2.0f }, { pid::limCeiling, -1.0f },
                                          { pid::compRatio, 1.3f }, { pid::compThreshold, -20.0f }, { pid::compAttack, 50.0f },
                                          { pid::compRelease, 600.0f } } },
            { "Punchy Rock", { { pid::limMode, 2 }, { pid::limInput, 6.0f }, { pid::limCeiling, -1.0f }, { pid::loPunch, 45.0f },
                               { pid::detail, 30.0f }, { pid::compRatio, 2.0f }, { pid::compThreshold, -16.0f }, { pid::compAttack, 25.0f } } },
            { "Modern Pop Loud", { { pid::limMode, 3 }, { pid::limInput, 8.0f }, { pid::limCeiling, -1.0f }, { pid::loPunch, 30.0f },
                                   { pid::detail, 25.0f }, { pid::saturation, 15.0f }, { pid::compRatio, 1.8f }, { pid::compThreshold, -16.0f } } },
            { "Hip-Hop Low End", { { pid::limMode, 1 }, { pid::limInput, 7.0f }, { pid::limCeiling, -1.0f }, { pid::loPunch, 60.0f },
                                   { pid::loPunchFreq, 90.0f }, { pid::compRatio, 2.0f }, { pid::compScHpf, 60.0f } } },
            { "EDM Club", { { pid::limMode, 3 }, { pid::limInput, 10.0f }, { pid::limCeiling, -0.5f }, { pid::drive, 30.0f },
                            { pid::saturation, 25.0f }, { pid::loPunch, 35.0f }, { pid::detail, 20.0f } } },
            { "Mid/Side Glue", { { pid::limMode, 0 }, { pid::limInput, 4.0f }, { pid::compStereo, 1 }, { pid::compMsLink, 50.0f },
                                 { pid::compGrWidth, 80.0f }, { pid::compRatio, 2.0f }, { pid::compThreshold, -20.0f } } },
            { "Streaming Safe (-1 dBTP)", { { pid::limMode, 1 }, { pid::limInput, 5.0f }, { pid::limCeiling, -1.0f }, { pid::truePeak, 1.0f } } },
            { "CD Final 16-bit", { { pid::limMode, 0 }, { pid::limInput, 6.0f }, { pid::limCeiling, -0.3f }, { pid::ditherBits, 1 },
                                   { pid::noiseShape, 3 } } },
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
