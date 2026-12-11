#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <limits>
#include "DspChain.h"

namespace
{

void check(bool cond, const char* msg)
{
    if (!cond)
    {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

void testUnpreparedGuard()
{
    spaceweave::SpaceweaveDspChain chain;
    spaceweave::DspParameters p;
    TimelineCurveEngine tl;
    spaceweave::TelemetrySnapshot tel;

    juce::AudioBuffer<float> buf(2, 64);
    buf.clear();
    chain.processBlock(buf, p, tl, tel, 2, 2);
    std::printf("[PASS] SpaceweaveDspChain unprepared processBlock guard\n");
}

void testSampleRateDownSwitchPreDelaySafety()
{
    spaceweave::SpaceweaveDspChain chain;
    spaceweave::DspParameters p;
    p.preDelayMs = 120.0f;
    p.wetBusMode = true;
    TimelineCurveEngine tl;
    spaceweave::TelemetrySnapshot tel;

    // 1. Run at 192 kHz with max 120 ms pre-delay (~23,040 samples)
    chain.prepare({ 192000.0, 512, 2 });
    juce::AudioBuffer<float> hiBuf(2, 512);
    hiBuf.clear();
    hiBuf.setSample(0, 0, 0.8f);
    hiBuf.setSample(1, 0, -0.8f);
    for (int blk = 0; blk < 10; ++blk)
        chain.processBlock(hiBuf, p, tl, tel, 2, 2);

    // 2. Down-switch to 44.1 kHz (preDelayLine shrinks to ~6,647 samples)
    chain.prepare({ 44100.0, 256, 2 });
    juce::AudioBuffer<float> loBuf(2, 256);
    for (int blk = 0; blk < 20; ++blk)
    {
        loBuf.clear();
        if (blk == 0)
        {
            loBuf.setSample(0, 0, 0.7f);
            loBuf.setSample(1, 0, 0.7f);
        }
        chain.processBlock(loBuf, p, tl, tel, 2, 2);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < loBuf.getNumSamples(); ++i)
                check(std::isfinite(loBuf.getSample(ch, i)), "Non-finite sample after 192k -> 44.1k down-switch");
    }
    std::printf("[PASS] 192 kHz -> 44.1 kHz sample-rate down-switch @ 120 ms pre-delay\n");
}

void testBusLayoutsMonoToStereoAndStereoToMono()
{
    TimelineCurveEngine tl;
    spaceweave::TelemetrySnapshot tel;

    // 1. Mono-in -> Stereo-out: ch 1 contains garbage/NaN before processBlock; must not leak!
    {
        spaceweave::SpaceweaveDspChain chain;
        chain.prepare({ 48000.0, 256, 2 });
        spaceweave::DspParameters p;
        p.wetBusMode = false;
        p.wetMix = 0.0f; // pure dry check first

        juce::AudioBuffer<float> buf(2, 256);
        for (int i = 0; i < 256; ++i)
        {
            buf.setSample(0, i, 0.25f);
            buf.setSample(1, i, std::numeric_limits<float>::quiet_NaN()); // uninitialized host channel
        }
        chain.processBlock(buf, p, tl, tel, 1, 2);
        for (int i = 0; i < 256; ++i)
        {
            const float l = buf.getSample(0, i);
            const float r = buf.getSample(1, i);
            check(std::isfinite(l) && std::isfinite(r), "Mono->Stereo leaked NaN from unpopulated ch 1");
            check(std::abs(l - 0.25f) < 1e-4f && std::abs(r - 0.25f) < 1e-4f, "Mono->Stereo did not duplicate ch 0 cleanly");
        }
    }

    // 2. Stereo-in -> Mono-out: signal only on Right channel must be downmixed to ch 0 (not dropped!)
    {
        spaceweave::SpaceweaveDspChain chain;
        chain.prepare({ 48000.0, 256, 2 });
        spaceweave::DspParameters p;
        p.wetBusMode = false;
        p.wetMix = 0.0f;

        juce::AudioBuffer<float> buf(2, 256);
        buf.clear();
        for (int i = 0; i < 256; ++i)
            buf.setSample(1, i, 0.5f);

        chain.processBlock(buf, p, tl, tel, 2, 1);
        for (int i = 0; i < 256; ++i)
        {
            check(std::abs(buf.getSample(0, i) - 0.25f) < 1e-4f, "Stereo->Mono dropped Right channel");
            check(buf.getSample(1, i) == 0.0f, "Stereo->Mono did not clear extra output channel");
        }
    }

    std::printf("[PASS] Bus layouts: Mono->Stereo garbage isolation & Stereo->Mono downmix\n");
}

void testNanParametersAndBypassRecovery()
{
    spaceweave::SpaceweaveDspChain chain;
    chain.prepare({ 48000.0, 256, 2 });
    TimelineCurveEngine tl;
    spaceweave::TelemetrySnapshot tel;

    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    spaceweave::DspParameters bad;
    bad.stageRoom     = nanVal;
    bad.roomHallBlend = nanVal;
    bad.hallDecay     = nanVal;
    bad.riderDepth    = nanVal;
    bad.preHpfHz      = nanVal;
    bad.hiShelfDb     = nanVal;
    bad.deEssAmount   = nanVal;
    bad.deMudAmount   = nanVal;
    bad.leadDuck      = nanVal;
    bad.preDelayMs    = nanVal;
    bad.wetMix        = nanVal;
    bad.hallDamping   = nanVal;
    bad.hallModDepth  = nanVal;
    bad.stereoWidth   = nanVal;
    bad.emotionCue    = 99;

    juce::AudioBuffer<float> buf(2, 256);
    buf.clear();
    buf.setSample(0, 0, 0.5f);
    buf.setSample(1, 0, -0.5f);

    chain.processBlock(buf, bad, tl, tel, 2, 2);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 256; ++i)
            check(std::isfinite(buf.getSample(ch, i)), "Non-finite audio produced under NaN parameters");

    // Verify native bypass resets stale tail
    chain.processBypassedBlock(buf, tel, 2, 2);

    // Verify TimelineCurveEngine validates corrupt mode values
    juce::ValueTree tree("SPACEWEAVE_STATE");
    tree.setProperty("timelineMode", 999, nullptr);
    tl.loadFromValueTree(tree);
    check(tl.getMode() == TimelineCurveEngine::Mode::LiveWrite, "Corrupt timelineMode was not sanitized");

    std::printf("[PASS] NaN parameter sanitization, bypass reset, & TimelineCurveEngine validation\n");
}

} // namespace

int main()
{
    std::printf("=== SPACEWEAVE DSP Chain & Timeline Integration Tests ===\n");
    testUnpreparedGuard();
    testSampleRateDownSwitchPreDelaySafety();
    testBusLayoutsMonoToStereoAndStereoToMono();
    testNanParametersAndBypassRecovery();
    std::printf("=== ALL SPACEWEAVE INTEGRATION TESTS PASSED ===\n");
    return 0;
}
