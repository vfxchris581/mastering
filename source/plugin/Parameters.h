// AURUM Master — parameter definitions (host-automatable, shared by plug-in and standalone)
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/EngineParams.h"

namespace aurum
{
namespace pid
{
    // global
    inline constexpr const char* bypass = "bypass";
    inline constexpr const char* inputGain = "in_gain";
    inline constexpr const char* outputGain = "out_gain";
    // bus compressor
    inline constexpr const char* compOn = "comp_on";
    inline constexpr const char* compThreshold = "comp_threshold";
    inline constexpr const char* compRatio = "comp_ratio";
    inline constexpr const char* compAttack = "comp_attack";
    inline constexpr const char* compRelease = "comp_release";
    inline constexpr const char* compMakeup = "comp_makeup";
    inline constexpr const char* compAutoGain = "comp_autogain";
    inline constexpr const char* compMix = "comp_mix";
    inline constexpr const char* compLink = "comp_link";
    inline constexpr const char* compScHpf = "comp_schpf";
    inline constexpr const char* compScLpf = "comp_sclpf";
    inline constexpr const char* compExtSc = "comp_extsc";
    // maximizer
    inline constexpr const char* limOn = "lim_on";
    inline constexpr const char* limThreshold = "lim_threshold";
    inline constexpr const char* limCeiling = "lim_ceiling";
    inline constexpr const char* limCharacter = "lim_character";
    inline constexpr const char* truePeak = "truepeak";
    // soft clip
    inline constexpr const char* clipOn = "clip_on";
    inline constexpr const char* clipAmount = "clip_amount";
    inline constexpr const char* clipShape = "clip_shape";
    inline constexpr const char* clipHarmonics = "clip_harmonics";
    // dither
    inline constexpr const char* ditherBits = "dither_bits";
    inline constexpr const char* noiseShape = "noise_shape";
    // monitoring
    inline constexpr const char* solo = "solo";
    inline constexpr const char* difference = "difference";
    inline constexpr const char* constantGain = "const_gain";
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

/** Cached raw parameter pointers -> engine parameter struct (lock-free, audio-thread safe). */
class ParameterBridge
{
public:
    explicit ParameterBridge (juce::AudioProcessorValueTreeState& apvts);
    ~ParameterBridge();
    mdsp::EngineParams read() const noexcept;
private:
    struct Ptrs;
    std::unique_ptr<Ptrs> p;
};

} // namespace aurum
