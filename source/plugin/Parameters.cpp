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

    // ---------------- compressor ----------------
    ps.push_back (std::make_unique<APB> (id (pid::compOn), "Compressor On", true));
    ps.push_back (std::make_unique<APF> (id (pid::compInput), "Comp Input", NR (-12.0f, 12.0f, 0.01f), 0.0f, dbAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compThreshold), "Comp Threshold", NR (-40.0f, 0.0f, 0.01f), -12.0f, dbAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compRatio), "Comp Ratio", skewed (1.0f, 20.0f, 3.0f), 1.5f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + ":1"; })));
    ps.push_back (std::make_unique<APF> (id (pid::compAttack), "Comp Attack", skewed (0.1f, 100.0f, 10.0f), 30.0f, msAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compRelease), "Comp Release", skewed (10.0f, 2000.0f, 250.0f), 300.0f, msAttr()));
    ps.push_back (std::make_unique<APB> (id (pid::compAutoRelease), "Comp Auto Release", true));
    ps.push_back (std::make_unique<APF> (id (pid::compKnee), "Comp Knee", NR (0.0f, 12.0f, 0.01f), 6.0f, dbAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compMakeup), "Comp Makeup", NR (-12.0f, 12.0f, 0.01f), 0.0f, dbAttr()));
    ps.push_back (std::make_unique<APB> (id (pid::compAutoMakeup), "Comp Auto Makeup", false));
    ps.push_back (std::make_unique<APF> (id (pid::compMix), "Comp Mix", NR (0.0f, 100.0f, 0.1f), 100.0f, pctAttr()));
    ps.push_back (std::make_unique<APC> (id (pid::compStereo), "Comp Stereo Mode", juce::StringArray { "Stereo", "Mid/Side" }, 0));
    ps.push_back (std::make_unique<APF> (id (pid::compMsLink), "Comp M/S Link", NR (0.0f, 100.0f, 0.1f), 100.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compGrWidth), "Comp GR Width", NR (0.0f, 200.0f, 0.1f), 100.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compSideThr), "Comp Side Threshold", NR (-12.0f, 12.0f, 0.01f), 0.0f, dbAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::compScHpf), "Comp SC High-Pass", skewed (20.0f, 500.0f, 100.0f), 20.0f, hzAttr (20.5f)));
    ps.push_back (std::make_unique<APF> (id (pid::compScLpf), "Comp SC Low-Pass", skewed (1000.0f, 20000.0f, 6000.0f), 20000.0f, hzAttr (-1.0f, 19999.0f)));

    // ---------------- maximizer ----------------
    ps.push_back (std::make_unique<APB> (id (pid::limOn), "Maximizer On", true));
    ps.push_back (std::make_unique<APC> (id (pid::limMode), "Maximizer Mode", juce::StringArray { "Clear", "Tight", "Punchy", "Loud" }, 0));
    ps.push_back (std::make_unique<APF> (id (pid::limInput), "Max Input Gain", NR (0.0f, 24.0f, 0.01f), 0.0f, dbAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::limCeiling), "Output Ceiling", NR (-12.0f, 0.0f, 0.01f), -1.0f, dbAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::loPunch), "LoPunch", NR (0.0f, 100.0f, 0.1f), 0.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::detail), "Detail", NR (0.0f, 100.0f, 0.1f), 0.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::drive), "Drive", NR (0.0f, 100.0f, 0.1f), 0.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::transients), "Transients", NR (-100.0f, 100.0f, 0.1f), 0.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::balance), "Balance", NR (-100.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            const int i = juce::roundToInt (v);
            return i == 0 ? juce::String ("Centre") : (i < 0 ? "Low " + juce::String (-i) : "High " + juce::String (i));
        })));
    ps.push_back (std::make_unique<APF> (id (pid::limAmount), "Limiter Amount", NR (0.0f, 100.0f, 0.1f), 100.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::saturation), "Saturation", NR (0.0f, 100.0f, 0.1f), 0.0f, pctAttr()));
    ps.push_back (std::make_unique<APB> (id (pid::truePeak), "True Peak", true));
    ps.push_back (std::make_unique<APF> (id (pid::trResponse), "Transient Response", NR (0.0f, 100.0f, 0.1f), 50.0f, pctAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::loPunchFreq), "LoPunch Frequency", skewed (40.0f, 300.0f, 120.0f), 120.0f, hzAttr()));
    ps.push_back (std::make_unique<APF> (id (pid::detailFreq), "Detail Frequency", skewed (1500.0f, 12000.0f, 4000.0f), 4000.0f, hzAttr()));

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
    enum Idx { bypass, compOn, compInput, compThr, compRatio, compAtt, compRel, compAutoRel, compKnee, compMakeup,
               compAutoMakeup, compMix, compStereo, compMsLink, compGrWidth, compSideThr, compScHpf, compScLpf,
               limOn, limMode, limInput, limCeil, loPunch, detail, drive, transients, balance, limAmount, saturation,
               truePeak, trResp, loPunchFreq, detailFreq, ditherBits, noiseShape, solo, difference, constGain, count };
};

ParameterBridge::ParameterBridge (juce::AudioProcessorValueTreeState& apvts) : p (std::make_unique<Ptrs>())
{
    const char* ids[] = { pid::bypass, pid::compOn, pid::compInput, pid::compThreshold, pid::compRatio, pid::compAttack,
                          pid::compRelease, pid::compAutoRelease, pid::compKnee, pid::compMakeup, pid::compAutoMakeup,
                          pid::compMix, pid::compStereo, pid::compMsLink, pid::compGrWidth, pid::compSideThr, pid::compScHpf,
                          pid::compScLpf, pid::limOn, pid::limMode, pid::limInput, pid::limCeiling, pid::loPunch, pid::detail,
                          pid::drive, pid::transients, pid::balance, pid::limAmount, pid::saturation, pid::truePeak,
                          pid::trResponse, pid::loPunchFreq, pid::detailFreq, pid::ditherBits, pid::noiseShape, pid::solo,
                          pid::difference, pid::constantGain };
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
    e.compEnabled = b (P::compOn);
    e.compInputDb = f (P::compInput);
    e.compThresholdDb = f (P::compThr);
    e.compRatio = f (P::compRatio);
    e.compAttackMs = f (P::compAtt);
    e.compReleaseMs = f (P::compRel);
    e.compAutoRelease = b (P::compAutoRel);
    e.compKneeDb = f (P::compKnee);
    e.compMakeupDb = f (P::compMakeup);
    e.compAutoMakeup = b (P::compAutoMakeup);
    e.compMixPct = f (P::compMix);
    e.compStereoMode = (mdsp::CompStereoMode) juce::jlimit (0, 1, c (P::compStereo));
    e.compMsLinkPct = f (P::compMsLink);
    e.compGrWidthPct = f (P::compGrWidth);
    e.compSideThresholdOffsetDb = f (P::compSideThr);
    e.compScHpfHz = f (P::compScHpf);
    e.compScLpfHz = f (P::compScLpf);
    e.limEnabled = b (P::limOn);
    e.limMode = (mdsp::LimiterMode) juce::jlimit (0, 3, c (P::limMode));
    e.limInputDb = f (P::limInput);
    e.limCeilingDb = f (P::limCeil);
    e.loPunchPct = f (P::loPunch);
    e.detailPct = f (P::detail);
    e.drivePct = f (P::drive);
    e.transientsPct = f (P::transients);
    e.balancePct = f (P::balance);
    e.limiterAmountPct = f (P::limAmount);
    e.saturationPct = f (P::saturation);
    e.truePeak = b (P::truePeak);
    e.transientResponsePct = f (P::trResp);
    e.loPunchFreqHz = f (P::loPunchFreq);
    e.detailFreqHz = f (P::detailFreq);
    e.ditherBits = (mdsp::DitherBits) juce::jlimit (0, 2, c (P::ditherBits));
    e.noiseShape = (mdsp::NoiseShape) juce::jlimit (0, 3, c (P::noiseShape));
    e.solo = (mdsp::MonitorSolo) juce::jlimit (0, 4, c (P::solo));
    e.difference = b (P::difference);
    e.constantGain = b (P::constGain);
    return e;
}

} // namespace aurum
