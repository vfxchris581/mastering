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
    // compressor
    inline constexpr const char* compOn = "comp_on";
    inline constexpr const char* compInput = "comp_input";
    inline constexpr const char* compThreshold = "comp_threshold";
    inline constexpr const char* compRatio = "comp_ratio";
    inline constexpr const char* compAttack = "comp_attack";
    inline constexpr const char* compRelease = "comp_release";
    inline constexpr const char* compAutoRelease = "comp_autorelease";
    inline constexpr const char* compKnee = "comp_knee";
    inline constexpr const char* compMakeup = "comp_makeup";
    inline constexpr const char* compAutoMakeup = "comp_automakeup";
    inline constexpr const char* compMix = "comp_mix";
    inline constexpr const char* compStereo = "comp_stereo";
    inline constexpr const char* compMsLink = "comp_mslink";
    inline constexpr const char* compGrWidth = "comp_grwidth";
    inline constexpr const char* compSideThr = "comp_sidethr";
    inline constexpr const char* compScHpf = "comp_schpf";
    inline constexpr const char* compScLpf = "comp_sclpf";
    // maximizer
    inline constexpr const char* limOn = "lim_on";
    inline constexpr const char* limMode = "lim_mode";
    inline constexpr const char* limInput = "lim_input";
    inline constexpr const char* limCeiling = "lim_ceiling";
    inline constexpr const char* loPunch = "lopunch";
    inline constexpr const char* detail = "detail";
    inline constexpr const char* drive = "drive";
    inline constexpr const char* transients = "transients";
    inline constexpr const char* balance = "balance";
    inline constexpr const char* limAmount = "lim_amount";
    inline constexpr const char* saturation = "saturation";
    inline constexpr const char* truePeak = "truepeak";
    inline constexpr const char* trResponse = "tr_response";
    inline constexpr const char* loPunchFreq = "lopunch_freq";
    inline constexpr const char* detailFreq = "detail_freq";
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
