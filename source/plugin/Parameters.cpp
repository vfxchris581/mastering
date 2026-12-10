#include "Parameters.h"

namespace aurum
{
using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using APC = juce::AudioParameterChoice;
using NR = juce::NormalisableRange<float>;

static juce::ParameterID id (const char* s) { return { s, 1 }; }

static juce::AudioParameterFloatAttributes dbAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("dB")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; });
}
static juce::AudioParameterFloatAttributes pctAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });
}
static juce::AudioParameterFloatAttributes msAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("ms")
        .withStringFromValueFunction ([] (float v, int) { return v < 10.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms"; });
}
static juce::AudioParameterFloatAttributes hzAttr (float offBelow = -1.0f, float offAbove = 1.0e9f)
{
    return juce::AudioParameterFloatAttributes().withLabel ("Hz")
        .withStringFromValueFunction ([offBelow, offAbove] (float v, int)
        {
            if (v <= offBelow || v >= offAbove) return juce::String ("Off");
            return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        });
}
static NR skewed (float lo, float hi, float centre)
{
    NR r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> ps;

    ps.push_back (std::make_unique<APB> (id (pid::bypass), "Global Bypass", false));
    ps.push_back (std::make_unique<APF> (id (pid::inputGain), "Input Gain", NR (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::outputGain), "Output Gain", NR (-24.0f, 0.0f, 0.01f), 0.0f, dbAttr()));

    // ---------------- bus compressor ----------------
    ps.push_back (std::make_unique<APB> (id (pid::compOn), "Compressor On", true));
    ps.push_back (std::make_unique<APF> (id (pid::compThreshold), "Comp Threshold", NR (-40.0f, 0.0f, 0.01f), -10.0f, dbAttr()));
    ps.push_back (std::make_unique<APC> (id (pid::compRatio), "Comp Ratio", juce::StringArray { "2:1", "4:1", "10:1" }, 0));
    ps.push_back (std::make_unique<APC> (id (pid::compAttack), "Comp Attack",
                                         juce::StringArray { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 4));
    ps.push_back (std::make_unique<APC> (id (pid::compRelease), "Comp Release",
                                         juce::StringArray { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto" }, 4));
    ps.push_back (std::make_unique<APF> (id (pid::compMakeup), "Comp Makeup", NR (0.0f, 20.0f, 0.01f), 0.0f, dbAttr()));
    ps.push_back (std::make_unique<APB> (id (pid::compAutoGain), "Comp Auto Gain", false));
    ps.push_back (std::make_unique<APF> (id (pid::compMix), "Comp Mix", NR (0.0f, 100.0f, 0.1f), 100.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compLink), "Comp Stereo Link", NR (0.0f, 100.0f, 0.1f), 100.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compScHpf), "Comp SC High-Pass", skewed (20.0f, 500.0f, 100.0f), 20.0f, hzAttr (20.5f)));
    ps.push_back (std::make_unique<APF> (id (pid::compScLpf), "Comp SC Low-Pass", skewed (1000.0f, 20000.0f, 6000.0f), 20000.0f, hzAttr (-1.0f, 19999.0f)));
    ps.push_back (std::make_unique<APB> (id (pid::compExtSc), "Comp External Sidechain", false));

    // ---------------- maximizer ----------------
    ps.push_back (std::make_unique<APB> (id (pid::limOn), "Maximizer On", true));
    ps.push_back (std::make_unique<APF> (id (pid::limThreshold), "Max Threshold", NR (-30.0f, 0.0f, 0.01f), -1.0f, dbAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::limCeiling), "Output Ceiling", NR (-12.0f, 0.0f, 0.01f), -1.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dBTP")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " dB"; })));
    ps.push_back (std::make_unique<APF> (id (pid::limCharacter), "Character", NR (0.0f, 10.0f, 0.01f), 5.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            const juce::String n = v < 2.5f ? "Fast" : (v < 7.5f ? "Punchy" : "Smooth");
            return juce::String (v, 1) + " " + n;
        })));
    ps.push_back (std::make_unique<APB> (id (pid::truePeak), "True Peak", true));

    // ---------------- soft clip ----------------
    ps.push_back (std::make_unique<APB> (id (pid::clipOn), "Soft Clip On", true));
    ps.push_back (std::make_unique<APF> (id (pid::clipAmount), "Soft Clip", NR (0.0f, 100.0f, 0.1f), 0.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::clipShape), "Clip Shape", NR (0.0f, 100.0f, 0.1f), 30.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        { return juce::String (juce::roundToInt (v)) + (v < 34.0f ? " % soft" : (v < 67.0f ? " % medium" : " % firm")); })));
    ps.push_back (std::make_unique<APF> (id (pid::clipHarmonics), "Clip Harmonics", NR (0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        { return v < 0.5f ? juce::String ("Odd") : juce::String (juce::roundToInt (v)) + " % even"; })));

    // ---------------- dither ----------------
    ps.push_back (std::make_unique<APC> (id (pid::ditherBits), "Dither", juce::StringArray { "Off", "16-bit", "24-bit" }, 0));
    ps.push_back (std::make_unique<APC> (id (pid::noiseShape), "Noise Shaping", juce::StringArray { "None", "Flat", "Normal", "Ultra" }, 2));

    // ---------------- monitoring ----------------
    ps.push_back (std::make_unique<APC> (id (pid::solo), "Monitor Solo", juce::StringArray { "Off", "Mid", "Side", "Left", "Right" }, 0));
    ps.push_back (std::make_unique<APB> (id (pid::difference), "Difference", false));
    ps.push_back (std::make_unique<APB> (id (pid::constantGain), "Constant Gain", false));

    return { ps.begin(), ps.end() };
}

// ---------------------------------------------------------------------------------------

struct ParameterBridge::Ptrs
{
    std::atomic<float>* v[64] {};
    enum Idx { bypass, inGain, outGain, compOn, compThr, compRatio, compAtt, compRel, compMakeup, compAutoGain, compMix,
               compLink, compScHpf, compScLpf, compExtSc, limOn, limThr, limCeil, limChar, truePeak, clipOn, clipAmount,
               clipShape, clipHarm, ditherBits, noiseShape, solo, difference, constGain, count };
};

ParameterBridge::ParameterBridge (juce::AudioProcessorValueTreeState& apvts) : p (std::make_unique<Ptrs>())
{
    const char* ids[] = { pid::bypass, pid::inputGain, pid::outputGain, pid::compOn, pid::compThreshold, pid::compRatio,
                          pid::compAttack, pid::compRelease, pid::compMakeup, pid::compAutoGain, pid::compMix, pid::compLink,
                          pid::compScHpf, pid::compScLpf, pid::compExtSc, pid::limOn, pid::limThreshold, pid::limCeiling,
                          pid::limCharacter, pid::truePeak, pid::clipOn, pid::clipAmount, pid::clipShape, pid::clipHarmonics,
                          pid::ditherBits, pid::noiseShape, pid::solo, pid::difference, pid::constantGain };
    static_assert (sizeof (ids) / sizeof (ids[0]) == Ptrs::count, "parameter table mismatch");
    for (int i = 0; i < Ptrs::count; ++i)
    {
        p->v[i] = apvts.getRawParameterValue (ids[i]);
        jassert (p->v[i] != nullptr);
    }
}

ParameterBridge::~ParameterBridge() = default;

mdsp::EngineParams ParameterBridge::read() const noexcept
{
    auto f = [this] (int i) { return (double) p->v[i]->load (std::memory_order_relaxed); };
    auto b = [this] (int i) { return p->v[i]->load (std::memory_order_relaxed) >= 0.5f; };
    auto c = [this] (int i) { return juce::roundToInt (p->v[i]->load (std::memory_order_relaxed)); };
    using P = Ptrs;
    mdsp::EngineParams e;
    e.globalBypass = b (P::bypass);
    e.inputGainDb = f (P::inGain);
    e.outputGainDb = f (P::outGain);
    e.compEnabled = b (P::compOn);
    e.compThresholdDb = f (P::compThr);
    e.compRatioIndex = juce::jlimit (0, 2, c (P::compRatio));
    e.compAttackIndex = juce::jlimit (0, 5, c (P::compAtt));
    e.compReleaseIndex = juce::jlimit (0, 4, c (P::compRel));
    e.compMakeupDb = f (P::compMakeup);
    e.compAutoGain = b (P::compAutoGain);
    e.compMixPct = f (P::compMix);
    e.compLinkPct = f (P::compLink);
    e.compScHpfHz = f (P::compScHpf);
    e.compScLpfHz = f (P::compScLpf);
    e.compExternalSc = b (P::compExtSc);
    e.limEnabled = b (P::limOn);
    e.limThresholdDb = f (P::limThr);
    e.limCeilingDb = f (P::limCeil);
    e.limCharacter = f (P::limChar);
    e.truePeak = b (P::truePeak);
    e.clipEnabled = b (P::clipOn);
    e.clipAmountPct = f (P::clipAmount);
    e.clipShapePct = f (P::clipShape);
    e.clipHarmonicsPct = f (P::clipHarm);
    e.ditherBits = (mdsp::DitherBits) juce::jlimit (0, 2, c (P::ditherBits));
    e.noiseShape = (mdsp::NoiseShape) juce::jlimit (0, 3, c (P::noiseShape));
    e.solo = (mdsp::MonitorSolo) juce::jlimit (0, 4, c (P::solo));
    e.difference = b (P::difference);
    e.constantGain = b (P::constGain);
    return e;
}

} // namespace aurum
