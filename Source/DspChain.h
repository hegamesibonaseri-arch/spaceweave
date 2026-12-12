#pragma once
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include "RealtimeFilters.h"
#include "ModulatedFdnHall.h"
#include "StageRoomEngine.h"
#include "DattorroPlateEngine.h"
#include "CreativeEffectsEngine.h"
#include "ConvolutionStageEngine.h"
#include "TimelineCurveEngine.h"

namespace spaceweave
{

struct DspParameters
{
    float stageRoom     = 0.48f;   // 0..1 room send & room size (0.45..1.55 s RT60)
    float roomHallBlend = 0.55f;   // 0..1 (0 = pure Room, 1 = pure Hall)
    float hallDecay     = 2.60f;   // 0.4..4.5 seconds (calibrated 8x8 FDN Hall RT60)
    float riderDepth    = 0.50f;   // 0..1 emotion rider depth
    float preHpfHz      = 320.0f;  // 40..800 Hz
    float hiShelfDb     = -2.5f;   // -12..+3 dB @ 6.5 kHz
    float deEssAmount   = 0.45f;   // 0..1 pre-reverb 5.5-8.5 kHz sibilance reduction
    float deMudAmount   = 0.50f;   // 0..1 4-band parallel RMS adaptive post-tail cleanup
    float leadDuck      = 0.30f;   // 0..1 dry-RMS wet ducking
    float preDelayMs    = 22.0f;   // 0..120 ms (Lagrange3rd interpolation)
    float wetMix        = 1.00f;   // 0..1 (ignored in 100% Wet Bus mode)
    float hallDamping   = 0.34f;   // 0..0.95 per-preset Hall HF absorption
    float hallModDepth  = 0.65f;   // 0..1.0 per-preset Hall LFO modulation depth
    float stereoWidth   = 1.00f;   // 0..1.0 per-preset stereo width
    float lfDamping     = 0.72f;   // 0.30..1.0 LF decay multiplier (250 Hz loop shelf)
    float roomDepth     = 0.55f;   // 0..1.0 front-to-back ER-to-Tail Depth
    float bloomDiff     = 0.62f;   // 0.20..0.85 input diffusion / attack bloom
    float delayMix      = 0.00f;   // 0..1.0 parallel BPM-synced stereo delay
    float shimmerAmount = 0.00f;   // 0..1.0 wet-only +12st shimmer layer
    int   engineMode    = 0;       // 0 = Hall, 1 = Plate, 2 = Bloom
    int   delaySync     = 2;       // 0=1/16, 1=1/8, 2=1/8D, 3=1/4, 4=1/4D
    bool  useIrStage    = false;   // true = use loaded convolution IR for Layer 1
    bool  freeze        = false;   // true = infinite modulated hold on Hall/Plate
    bool  wetBusMode    = false;   // true = 100% wet bus, false = equal-power insert blend
    bool  bypassed      = false;
    int   emotionCue    = 2;       // 0..5 cue index
};

struct TelemetrySnapshot
{
    std::atomic<float> inputDb    { -60.0f };
    std::atomic<float> outLeftDb  { -60.0f };
    std::atomic<float> outRightDb { -60.0f };
    std::atomic<float> deEssGrDb  { 0.0f };
    std::atomic<float> duckGrDb   { 0.0f };
    std::atomic<float> rideDb     { 0.0f };
    std::array<std::atomic<float>, 4> deMudGrDb {};
};

class SpaceweaveDspChain
{
public:
    static constexpr int   kControlBlockSize      = 64;
    static constexpr float kDeEssThresholdDb      = -27.9588f; // 0.04 linear
    static constexpr float kDeEssKneeDb           = 4.0f;
    static constexpr float kDeEssGateLinear       = 0.02f;
    static constexpr float kDeMudNoiseFloor       = 0.002f;    // -54 dBFS
    static constexpr float kDeMudKneeDb           = 3.0f;
    static constexpr float kDuckThresholdDb       = -29.1186f; // 0.035 RMS
    static constexpr float kDuckKneeDb            = 4.0f;
    static constexpr float kDuckGateLinear        = 0.015f;
    static constexpr float kHallOnsetCompSeconds  = 0.020f;    // 20 ms FDN onset compensation

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = std::isfinite(spec.sampleRate) ? std::max(8000.0, spec.sampleRate) : 48000.0;

        dryBuffer.setSize(2, kControlBlockSize, false, true, true);
        roomBuffer.setSize(2, kControlBlockSize, false, true, true);
        irRoomBuffer.setSize(2, kControlBlockSize, false, true, true);
        hallBuffer.setSize(2, kControlBlockSize, false, true, true);
        plateBuffer.setSize(2, kControlBlockSize, false, true, true);
        wetBuffer.setSize(2, kControlBlockSize, false, true, true);

        juce::dsp::ProcessSpec stereoSpec { sampleRate, static_cast<juce::uint32>(kControlBlockSize), 2 };

        static constexpr std::array<float, 4> kDeMudFreqs { 220.0f, 480.0f, 1800.0f, 5200.0f };
        for (size_t ch = 0; ch < 2; ++ch)
        {
            preHpf[ch].prepare(sampleRate);
            preHiShelf[ch].prepare(sampleRate);
            deEssDetectorBp[ch].prepare(sampleRate);
            deEssDetectorBp[ch].setBandPass(6800.0f, 2.2f);
            wetDcBlocker[ch].prepare(sampleRate, 10.0);
            safetyLimiter[ch].reset();

            for (size_t b = 0; b < 4; ++b)
            {
                deMudDetector[b][ch].prepare(sampleRate);
                deMudDetector[b][ch].setBandPass(kDeMudFreqs[b], 1.4f);
            }
        }

        maxPreDelaySamples = static_cast<int>(std::ceil(sampleRate * 0.15)) + 32;
        preDelayLine.setMaximumDelayInSamples(maxPreDelaySamples);
        preDelayLine.prepare(stereoSpec);

        stageRoom.prepare(sampleRate);
        hallFdn.prepare(sampleRate);
        plateEngine.prepare(sampleRate);
        stereoDelay.prepare(sampleRate);
        shimmerEngine.prepare(sampleRate);
        convolutionStage.prepare(stereoSpec);
        wetSideHpf.prepare(sampleRate);
        wetSideHpf.setCutoff(160.0f, 0.70710678f);
        inputRollLpCoeff = static_cast<float>(std::exp(-kTwoPi * std::min(15500.0, sampleRate * 0.44) / sampleRate));
        inputRollState.fill(0.0f);

        hpfHzSmooth.reset(sampleRate, 0.015);
        hpfHzSmooth.setCurrentAndTargetValue(340.0f);
        hiShelfDbSmooth.reset(sampleRate, 0.015);
        hiShelfDbSmooth.setCurrentAndTargetValue(-2.5f);
        roomGainSmooth.reset(sampleRate, 0.02);
        roomGainSmooth.setCurrentAndTargetValue(0.0f);
        hallGainSmooth.reset(sampleRate, 0.02);
        hallGainSmooth.setCurrentAndTargetValue(0.0f);
        dryMixGainSmooth.reset(sampleRate, 0.015);
        dryMixGainSmooth.setCurrentAndTargetValue(0.0f);
        wetMixGainSmooth.reset(sampleRate, 0.015);
        wetMixGainSmooth.setCurrentAndTargetValue(1.0f);
        rideGainSmooth.reset(sampleRate, 0.025);
        rideGainSmooth.setCurrentAndTargetValue(1.0f);
        preDelaySmooth.reset(sampleRate, 0.02);
        preDelaySmooth.setCurrentAndTargetValue(0.0f);
        bypassMixSmooth.reset(sampleRate, 0.01);
        bypassMixSmooth.setCurrentAndTargetValue(1.0f);
        plateXfadeSmooth.reset(sampleRate, 0.030);
        plateXfadeSmooth.setCurrentAndTargetValue(0.0f);
        irXfadeSmooth.reset(sampleRate, 0.030);
        irXfadeSmooth.setCurrentAndTargetValue(0.0f);

        deEssAttackCoeff  = calcCoeff(0.002);
        deEssReleaseCoeff = calcCoeff(0.045);
        duckAttackCoeff   = calcCoeff(0.012 * 0.5);
        duckReleaseCoeff  = calcCoeff(0.180 * 0.5);
        deMudAttackCoeff  = calcCoeff(0.025 * 0.5);
        deMudReleaseCoeff = calcCoeff(0.220 * 0.5);
        broadbandEnvCoeff = calcCoeff(0.080 * 0.5);
        riderAttackCoeff  = calcCoeff(0.100 * 0.5);
        riderReleaseCoeff = calcCoeff(0.250 * 0.5);

        wasFullyBypassed = false;
        prepared = true;
        reset();
    }

    void reset() noexcept
    {
        preDelayLine.reset();
        stageRoom.reset();
        hallFdn.reset();
        plateEngine.reset();
        stereoDelay.reset();
        shimmerEngine.reset();
        convolutionStage.reset();
        wetSideHpf.reset();
        inputRollState.fill(0.0f);
        deEssEnv = 0.0f;
        duckPowerEnv = 0.0f;
        wetBroadbandPowerEnv = 0.0f;
        riderPowerEnv = 0.0f;
        deMudPowerEnv.fill(0.0f);
        cachedHpfHz = -1.0f;
        cachedHiShelfDb = -999.0f;
        needsSmootherSnap = true;
        preDelaySmooth.setCurrentAndTargetValue(0.0f);
        for (size_t ch = 0; ch < 2; ++ch)
        {
            preHpf[ch].reset();
            preHiShelf[ch].reset();
            deEssDetectorBp[ch].reset();
            wetDcBlocker[ch].reset();
            safetyLimiter[ch].reset();
            for (size_t b = 0; b < 4; ++b)
                deMudDetector[b][ch].reset();
        }
    }

    static DspParameters sanitizeParameters(const DspParameters& in) noexcept
    {
        auto safe = [](float v, float fallback, float lo, float hi) noexcept -> float
        {
            return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
        };

        DspParameters out;
        out.stageRoom     = safe(in.stageRoom,     0.48f,  0.0f,  1.0f);
        out.roomHallBlend = safe(in.roomHallBlend, 0.68f,  0.0f,  1.0f);
        out.hallDecay     = safe(in.hallDecay,     2.60f,  0.4f,  4.5f);
        out.riderDepth    = safe(in.riderDepth,    0.55f,  0.0f,  1.0f);
        out.preHpfHz      = safe(in.preHpfHz,    340.0f,  30.0f, 900.0f);
        out.hiShelfDb     = safe(in.hiShelfDb,    -2.5f, -12.0f,  6.0f);
        out.deEssAmount   = safe(in.deEssAmount,   0.25f,  0.0f,  1.0f);
        out.deMudAmount   = safe(in.deMudAmount,   0.50f,  0.0f,  1.0f);
        out.leadDuck      = safe(in.leadDuck,      0.25f,  0.0f,  1.0f);
        out.preDelayMs    = safe(in.preDelayMs,   28.0f,   0.0f, 120.0f);
        out.wetMix        = safe(in.wetMix,        0.35f,  0.0f,  1.0f);
        out.hallDamping   = safe(in.hallDamping,   0.34f,  0.0f,  0.95f);
        out.hallModDepth  = safe(in.hallModDepth,  0.68f,  0.0f,  1.0f);
        out.stereoWidth   = safe(in.stereoWidth,   1.00f,  0.0f,  1.0f);
        out.lfDamping     = safe(in.lfDamping,     0.72f,  0.30f, 1.0f);
        out.roomDepth     = safe(in.roomDepth,     0.55f,  0.0f,  1.0f);
        out.bloomDiff     = safe(in.bloomDiff,     0.62f,  0.20f, 0.85f);
        out.delayMix      = safe(in.delayMix,      0.00f,  0.0f,  1.0f);
        out.shimmerAmount = safe(in.shimmerAmount, 0.00f,  0.0f,  1.0f);
        out.engineMode    = juce::jlimit(0, 2, in.engineMode);
        out.delaySync     = juce::jlimit(0, 4, in.delaySync);
        out.useIrStage    = in.useIrStage;
        out.freeze        = in.freeze;
        out.wetBusMode    = in.wetBusMode;
        out.bypassed      = in.bypassed;
        out.emotionCue    = juce::jlimit(0, 5, in.emotionCue);
        return out;
    }

    static float computeEmotionRiderDb(const DspParameters& p, float continuousStereoRms) noexcept
    {
        static constexpr std::array<float, 6> kCueTargetsDb { -3.5f, -1.5f, 0.0f, +2.5f, +5.5f, +4.0f };
        const int cueIdx = juce::jlimit(0, 5, p.emotionCue);
        const float cueDb = kCueTargetsDb[static_cast<size_t>(cueIdx)];
        const float safeRms = std::isfinite(continuousStereoRms) ? continuousStereoRms : 0.0f;
        const float phraseLift = juce::jlimit(-2.0f, 2.5f, (safeRms - 0.12f) * 8.0f);
        return juce::jlimit(-12.0f, 9.0f, (cueDb + phraseLift * 0.35f) * p.riderDepth);
    }

    void processBlock(juce::AudioBuffer<float>& ioBuffer,
                      const DspParameters& rawParams,
                      TimelineCurveEngine& timeline,
                      TelemetrySnapshot& telemetry,
                      int numInputChannels = -1,
                      int numOutputChannels = -1) noexcept
    {
        juce::ScopedNoDenormals noDenormals;

        const int totalSamples = ioBuffer.getNumSamples();
        const int bufChannels = ioBuffer.getNumChannels();
        if (!prepared || totalSamples <= 0 || bufChannels <= 0)
            return;

        const int inCh  = std::clamp((numInputChannels  > 0) ? numInputChannels  : bufChannels, 1, bufChannels);
        const int outCh = std::clamp((numOutputChannels > 0) ? numOutputChannels : bufChannels, 1, bufChannels);

        const DspParameters p = sanitizeParameters(rawParams);

        if (needsSmootherSnap)
        {
            snapSmoothersToParameters(p);
            needsSmootherSnap = false;
        }

        bypassMixSmooth.setTargetValue(p.bypassed ? 0.0f : 1.0f);
        if (p.bypassed && !bypassMixSmooth.isSmoothing())
        {
            processBypassedBlock(ioBuffer, telemetry, inCh, outCh);
            return;
        }
        wasFullyBypassed = false;

        const double basePpq = timeline.getCurrentPpq();
        const double quartersPerSample = timeline.isHostPlaying()
            ? (timeline.getCurrentBpm() / (60.0 * sampleRate))
            : 0.0;

        BlockTelemetry accum;
        int offset = 0;
        while (offset < totalSamples)
        {
            const int subSamples = std::min(kControlBlockSize, totalSamples - offset);
            const double subPpq = basePpq + static_cast<double>(offset) * quartersPerSample;
            processSubBlock(ioBuffer, offset, subSamples, inCh, outCh, p, timeline, subPpq, accum);
            offset += subSamples;
        }

        for (int ch = outCh; ch < bufChannels; ++ch)
            ioBuffer.clear(ch, 0, totalSamples);

        if (!isStateFinite())
            reset();

        telemetry.inputDb.store(linearPeakToDb(accum.inPeak), std::memory_order_relaxed);
        telemetry.outLeftDb.store(linearPeakToDb(accum.outPeakL), std::memory_order_relaxed);
        telemetry.outRightDb.store(linearPeakToDb(accum.outPeakR), std::memory_order_relaxed);
        telemetry.deEssGrDb.store(accum.maxDeEssGrDb, std::memory_order_relaxed);
        telemetry.duckGrDb.store(accum.maxDuckGrDb, std::memory_order_relaxed);
        telemetry.rideDb.store(accum.lastRiderDb, std::memory_order_relaxed);
        for (size_t b = 0; b < 4; ++b)
            telemetry.deMudGrDb[b].store(accum.bandGrDb[b], std::memory_order_relaxed);
    }

    void processBypassedBlock(juce::AudioBuffer<float>& ioBuffer,
                              TelemetrySnapshot& telemetry,
                              int numInputChannels = -1,
                              int numOutputChannels = -1) noexcept
    {
        juce::ScopedNoDenormals noDenormals;

        const int totalSamples = ioBuffer.getNumSamples();
        const int bufChannels  = ioBuffer.getNumChannels();
        if (totalSamples <= 0 || bufChannels <= 0)
            return;

        const int inCh  = std::clamp((numInputChannels  > 0) ? numInputChannels  : bufChannels, 1, bufChannels);
        const int outCh = std::clamp((numOutputChannels > 0) ? numOutputChannels : bufChannels, 1, bufChannels);

        if (!wasFullyBypassed)
        {
            if (prepared)
                reset();
            bypassMixSmooth.setCurrentAndTargetValue(0.0f);
            needsSmootherSnap = false;
            wasFullyBypassed = true;
        }

        float inPeak = 0.0f;
        float outPeakL = 0.0f;
        float outPeakR = 0.0f;

        const float* srcL = ioBuffer.getReadPointer(0);
        const float* srcR = ioBuffer.getReadPointer((inCh > 1) ? 1 : 0);
        float* dstL = ioBuffer.getWritePointer(0);
        float* dstR = (outCh > 1) ? ioBuffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < totalSamples; ++i)
        {
            const float sL = sanitizeSample(srcL[i]);
            const float sR = sanitizeSample(srcR[i]);
            inPeak = std::max(inPeak, std::max(std::abs(sL), std::abs(sR)));
            if (dstR != nullptr)
            {
                dstL[i] = sL;
                dstR[i] = sR;
                outPeakL = std::max(outPeakL, std::abs(sL));
                outPeakR = std::max(outPeakR, std::abs(sR));
            }
            else
            {
                const float mono = (inCh > 1) ? (0.5f * (sL + sR)) : sL;
                dstL[i] = mono;
                outPeakL = std::max(outPeakL, std::abs(mono));
                outPeakR = outPeakL;
            }
        }
        for (int ch = outCh; ch < bufChannels; ++ch)
            ioBuffer.clear(ch, 0, totalSamples);

        telemetry.inputDb.store(linearPeakToDb(inPeak), std::memory_order_relaxed);
        telemetry.outLeftDb.store(linearPeakToDb(outPeakL), std::memory_order_relaxed);
        telemetry.outRightDb.store(linearPeakToDb(outPeakR), std::memory_order_relaxed);
        telemetry.deEssGrDb.store(0.0f, std::memory_order_relaxed);
        telemetry.duckGrDb.store(0.0f, std::memory_order_relaxed);
        telemetry.rideDb.store(0.0f, std::memory_order_relaxed);
        for (size_t b = 0; b < 4; ++b)
            telemetry.deMudGrDb[b].store(0.0f, std::memory_order_relaxed);
    }

    ConvolutionStageEngine& getConvolutionStage() noexcept { return convolutionStage; }
    const ConvolutionStageEngine& getConvolutionStage() const noexcept { return convolutionStage; }

private:
    struct BlockTelemetry
    {
        float inPeak = 0.0f;
        float outPeakL = 0.0f;
        float outPeakR = 0.0f;
        float maxDeEssGrDb = 0.0f;
        float maxDuckGrDb = 0.0f;
        float lastRiderDb = 0.0f;
        std::array<float, 4> bandGrDb { 0.0f, 0.0f, 0.0f, 0.0f };
    };

    void snapSmoothersToParameters(const DspParameters& p) noexcept
    {
        bypassMixSmooth.setCurrentAndTargetValue(p.bypassed ? 0.0f : 1.0f);
        hpfHzSmooth.setCurrentAndTargetValue(p.preHpfHz);
        hiShelfDbSmooth.setCurrentAndTargetValue(p.hiShelfDb);

        const float preDelaySamp = std::clamp(p.preDelayMs * 0.001f * static_cast<float>(sampleRate),
                                              0.0f, static_cast<float>(maxPreDelaySamples));
        preDelaySmooth.setCurrentAndTargetValue(preDelaySamp);

        const float blendRad = p.roomHallBlend * juce::MathConstants<float>::halfPi;
        roomGainSmooth.setCurrentAndTargetValue(std::cos(blendRad) * (0.35f + 0.65f * p.stageRoom));
        hallGainSmooth.setCurrentAndTargetValue(std::sin(blendRad));

        if (p.wetBusMode)
        {
            dryMixGainSmooth.setCurrentAndTargetValue(0.0f);
            wetMixGainSmooth.setCurrentAndTargetValue(1.0f);
        }
        else
        {
            const float mixRad = p.wetMix * juce::MathConstants<float>::halfPi;
            dryMixGainSmooth.setCurrentAndTargetValue(std::cos(mixRad));
            wetMixGainSmooth.setCurrentAndTargetValue(std::sin(mixRad));
        }

        rideGainSmooth.setCurrentAndTargetValue(1.0f);
        plateXfadeSmooth.setCurrentAndTargetValue(p.engineMode == 1 ? 1.0f : 0.0f);
        irXfadeSmooth.setCurrentAndTargetValue((p.useIrStage && convolutionStage.hasLoadedIr()) ? 1.0f : 0.0f);
        cachedHpfHz = -1.0f;
        cachedHiShelfDb = -999.0f;
    }

    bool isStateFinite() const noexcept
    {
        if (!std::isfinite(deEssEnv) || !std::isfinite(duckPowerEnv)
         || !std::isfinite(wetBroadbandPowerEnv) || !std::isfinite(riderPowerEnv))
            return false;
        for (float v : deMudPowerEnv)
            if (!std::isfinite(v)) return false;
        if (!stageRoom.isFinite() || !hallFdn.isFinite() || !plateEngine.isFinite()
         || !stereoDelay.isFinite() || !shimmerEngine.isFinite())
            return false;
        for (size_t ch = 0; ch < 2; ++ch)
        {
            if (!preHpf[ch].isFinite() || !preHiShelf[ch].isFinite()
             || !deEssDetectorBp[ch].isFinite() || !wetDcBlocker[ch].isFinite()
             || !safetyLimiter[ch].isFinite())
                return false;
            for (size_t b = 0; b < 4; ++b)
                if (!deMudDetector[b][ch].isFinite()) return false;
        }
        return true;
    }

    void processSubBlock(juce::AudioBuffer<float>& ioBuffer,
                         int startSample,
                         int numSamples,
                         int inCh,
                         int outCh,
                         const DspParameters& p,
                         TimelineCurveEngine& timeline,
                         double subPpq,
                         BlockTelemetry& accum) noexcept
    {
        float* dryL = dryBuffer.getWritePointer(0);
        float* dryR = dryBuffer.getWritePointer(1);
        float* wetL = wetBuffer.getWritePointer(0);
        float* wetR = wetBuffer.getWritePointer(1);

        const float* srcL = ioBuffer.getReadPointer(0, startSample);
        const float* srcR = ioBuffer.getReadPointer((inCh > 1) ? 1 : 0, startSample);

        for (int i = 0; i < numSamples; ++i)
        {
            const float sL = sanitizeSample(srcL[i]);
            const float sR = sanitizeSample(srcR[i]);
            dryL[i] = sL; dryR[i] = sR;
            wetL[i] = sL; wetR[i] = sR;

            accum.inPeak = std::max(accum.inPeak, std::max(std::abs(sL), std::abs(sR)));

            const float pwr = 0.5f * (sL * sL + sR * sR);
            const float rc = (pwr > riderPowerEnv) ? riderAttackCoeff : riderReleaseCoeff;
            riderPowerEnv = pwr + rc * (riderPowerEnv - pwr);
        }

        const float continuousRms = std::sqrt(std::max(0.0f, riderPowerEnv));
        const float rawRiderDb    = computeEmotionRiderDb(p, continuousRms);
        const float activeRiderDb = timeline.processRideAtPpq(subPpq, rawRiderDb);
        accum.lastRiderDb = activeRiderDb;

        const float roomRt60  = 0.22f + p.stageRoom * 1.33f;
        const float roomWidth = std::clamp(p.stereoWidth * 0.88f, 0.0f, 1.0f);
        const float roomDamp  = std::clamp(p.hallDamping + 0.18f, 0.15f, 0.90f);
        stageRoom.setParameters(roomRt60, roomDamp, roomWidth, p.lfDamping, p.roomDepth);

        plateEngine.setParameters(p.hallDecay, p.hallDamping, p.hallModDepth, p.stereoWidth, p.lfDamping, p.bloomDiff, p.freeze);
        if (p.engineMode == 2)
        {
            hallFdn.setParameters(std::min(6.5f, p.hallDecay * 1.25f),
                                  std::max(0.08f, p.hallDamping * 0.80f),
                                  std::min(1.0f, p.hallModDepth * 1.25f),
                                  p.stereoWidth,
                                  p.lfDamping,
                                  std::min(0.85f, p.bloomDiff + 0.15f),
                                  p.freeze);
        }
        else
        {
            hallFdn.setParameters(p.hallDecay, p.hallDamping, p.hallModDepth, p.stereoWidth, p.lfDamping, p.bloomDiff, p.freeze);
        }

        hpfHzSmooth.setTargetValue(p.preHpfHz);
        hiShelfDbSmooth.setTargetValue(p.hiShelfDb);
        const float maxDelayF = static_cast<float>(maxPreDelaySamples);
        preDelaySmooth.setTargetValue(std::clamp(p.preDelayMs * 0.001f * static_cast<float>(sampleRate), 0.0f, maxDelayF));

        float* roomL = roomBuffer.getWritePointer(0);
        float* roomR = roomBuffer.getWritePointer(1);
        float* hallL = hallBuffer.getWritePointer(0);
        float* hallR = hallBuffer.getWritePointer(1);

        if (!hpfHzSmooth.isSmoothing())
        {
            const float hz = hpfHzSmooth.getCurrentValue();
            if (std::abs(hz - cachedHpfHz) > 1e-3f)
            {
                const auto c = TptHighPass::computeCoeffs(sampleRate, hz);
                preHpf[0].setCoeffs(c);
                preHpf[1].setCoeffs(c);
                cachedHpfHz = hz;
            }
        }
        if (!hiShelfDbSmooth.isSmoothing())
        {
            const float db = hiShelfDbSmooth.getCurrentValue();
            if (std::abs(db - cachedHiShelfDb) > 1e-3f)
            {
                const auto c = TptHighShelf::computeCoeffs(sampleRate, 6500.0f, db);
                preHiShelf[0].setCoeffs(c);
                preHiShelf[1].setCoeffs(c);
                cachedHiShelfDb = db;
            }
        }

        const float hallOnsetComp = static_cast<float>(kHallOnsetCompSeconds * sampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            if (hpfHzSmooth.isSmoothing())
            {
                const float hz = hpfHzSmooth.getNextValue();
                if ((i & 15) == 0 || !hpfHzSmooth.isSmoothing() || i == numSamples - 1)
                {
                    const auto c = TptHighPass::computeCoeffs(sampleRate, hz);
                    preHpf[0].setCoeffs(c);
                    preHpf[1].setCoeffs(c);
                    cachedHpfHz = hz;
                }
            }
            if (hiShelfDbSmooth.isSmoothing())
            {
                const float db = hiShelfDbSmooth.getNextValue();
                if ((i & 15) == 0 || !hiShelfDbSmooth.isSmoothing() || i == numSamples - 1)
                {
                    const auto c = TptHighShelf::computeCoeffs(sampleRate, 6500.0f, db);
                    preHiShelf[0].setCoeffs(c);
                    preHiShelf[1].setCoeffs(c);
                    cachedHiShelfDb = db;
                }
            }

            float sL = preHiShelf[0].processSample(preHpf[0].processSample(wetL[i]));
            float sR = preHiShelf[1].processSample(preHpf[1].processSample(wetR[i]));

            const float sibL = deEssDetectorBp[0].processSample(sL);
            const float sibR = deEssDetectorBp[1].processSample(sR);
            const float sibAbs = std::max(std::abs(sibL), std::abs(sibR));

            const float coeff = (sibAbs > deEssEnv) ? deEssAttackCoeff : deEssReleaseCoeff;
            deEssEnv = sibAbs + coeff * (deEssEnv - sibAbs);

            float deEssGr = 0.0f;
            if (p.deEssAmount > 0.001f && deEssEnv > kDeEssGateLinear)
            {
                const float overDb = fastGainToDb(deEssEnv) - kDeEssThresholdDb;
                deEssGr = computeSoftKneeGrDb(overDb, 1.4f * p.deEssAmount, kDeEssKneeDb, 10.0f);
            }
            accum.maxDeEssGrDb = std::min(accum.maxDeEssGrDb, deEssGr);

            if (deEssGr < -1e-4f)
            {
                const float sibScale = 1.0f - fastDbToGain(deEssGr);
                sL -= sibL * sibScale;
                sR -= sibR * sibScale;
            }

            const float dSamp = std::clamp(preDelaySmooth.getNextValue(), 0.0f, maxDelayF);
            // Compensate Hall FDN's implicit ~20 ms internal prime delay onset when preDelay > 0
            const float dHallSamp = std::clamp(dSamp - hallOnsetComp, 0.0f, maxDelayF);

            // Subtle hardware converter 15.5 kHz soft-roll + asymmetric preamp warmth (480L / EMT character)
            inputRollState[0] = (1.0f - inputRollLpCoeff) * sL + inputRollLpCoeff * inputRollState[0];
            inputRollState[1] = (1.0f - inputRollLpCoeff) * sR + inputRollLpCoeff * inputRollState[1];
            const float wDrive = (p.engineMode != 0) ? 0.045f : 0.025f;
            const float wL = inputRollState[0];
            const float wR = inputRollState[1];
            const float warmL = wL + wDrive * (wL * wL - 0.5f * wL * wL * wL);
            const float warmR = wR + wDrive * (wR * wR - 0.5f * wR * wR * wR);

            preDelayLine.pushSample(0, warmL);
            preDelayLine.pushSample(1, warmR);

            // Peek Hall tap without advancing read pointer, then pop Room tap advancing pointer
            hallL[i] = preDelayLine.popSample(0, dHallSamp, false);
            hallR[i] = preDelayLine.popSample(1, dHallSamp, false);
            roomL[i] = preDelayLine.popSample(0, dSamp, true);
            roomR[i] = preDelayLine.popSample(1, dSamp, true);
        }

        // Capture conditioned pre-reverb signal for parallel BPM-synced stereo delay (Tip 36)
        std::array<float, kControlBlockSize> delayInL {};
        std::array<float, kControlBlockSize> delayInR {};
        if (p.delayMix > 1e-4f)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                delayInL[static_cast<size_t>(i)] = roomL[i];
                delayInR[static_cast<size_t>(i)] = roomR[i];
            }
        }

        // Layer 1: Scoring Stage Room <-> Convolution IR with 30 ms click-free crossfade
        const bool wantIr = p.useIrStage && convolutionStage.hasLoadedIr();
        irXfadeSmooth.setTargetValue(wantIr ? 1.0f : 0.0f);
        const bool irSmoothing = irXfadeSmooth.isSmoothing();
        if (irSmoothing)
        {
            irRoomBuffer.copyFrom(0, 0, roomL, numSamples);
            irRoomBuffer.copyFrom(1, 0, roomR, numSamples);
            stageRoom.processStereo(roomL, roomR, numSamples);
            convolutionStage.processStereo(irRoomBuffer, numSamples);
            const float* irL = irRoomBuffer.getReadPointer(0);
            const float* irR = irRoomBuffer.getReadPointer(1);
            for (int i = 0; i < numSamples; ++i)
            {
                const float gIr = irXfadeSmooth.getNextValue();
                roomL[i] = roomL[i] * (1.0f - gIr) + irL[i] * gIr;
                roomR[i] = roomR[i] * (1.0f - gIr) + irR[i] * gIr;
            }
        }
        else if (wantIr)
        {
            convolutionStage.processStereo(roomBuffer, numSamples);
        }
        else
        {
            stageRoom.processStereo(roomL, roomR, numSamples);
        }

        // Layer 2: Hall / Bloom <-> Dattorro Plate with 30 ms click-free crossfade
        const bool wantPlate = (p.engineMode == 1);
        plateXfadeSmooth.setTargetValue(wantPlate ? 1.0f : 0.0f);
        const bool plateSmoothing = plateXfadeSmooth.isSmoothing();
        if (plateSmoothing)
        {
            plateBuffer.copyFrom(0, 0, hallL, numSamples);
            plateBuffer.copyFrom(1, 0, hallR, numSamples);
            hallFdn.processStereo(hallL, hallR, numSamples);
            float* plL = plateBuffer.getWritePointer(0);
            float* plR = plateBuffer.getWritePointer(1);
            plateEngine.processStereo(plL, plR, numSamples);
            for (int i = 0; i < numSamples; ++i)
            {
                const float gPl = plateXfadeSmooth.getNextValue();
                hallL[i] = hallL[i] * (1.0f - gPl) + plL[i] * gPl;
                hallR[i] = hallR[i] * (1.0f - gPl) + plR[i] * gPl;
            }
        }
        else if (wantPlate)
        {
            plateEngine.processStereo(hallL, hallR, numSamples);
        }
        else
        {
            hallFdn.processStereo(hallL, hallR, numSamples);
        }

        const float blendRad = p.roomHallBlend * juce::MathConstants<float>::halfPi;
        const float roomWeight = std::cos(blendRad) * (0.35f + 0.65f * p.stageRoom);
        const float hallWeight = std::sin(blendRad);
        roomGainSmooth.setTargetValue(roomWeight);
        hallGainSmooth.setTargetValue(hallWeight);

        // Calibrated +7 dB wet makeup gain to compensate for FDN/Room injection & tap scaling
        static constexpr float kWetMakeupGain = 2.25f;
        for (int i = 0; i < numSamples; ++i)
        {
            const float rG = roomGainSmooth.getNextValue() * kWetMakeupGain;
            const float hG = hallGainSmooth.getNextValue() * kWetMakeupGain;
            wetL[i] = roomL[i] * rG + hallL[i] * hG;
            wetR[i] = roomR[i] * rG + hallR[i] * hG;
        }

        // Wet-only +12st Shimmer layer (Tip 37) & parallel BPM-synced Stereo Delay (Tip 36)
        if (p.shimmerAmount > 1e-4f)
            shimmerEngine.processStereoAdd(wetL, wetR, numSamples, p.shimmerAmount);
        if (p.delayMix > 1e-4f)
            stereoDelay.processStereoAdd(delayInL.data(), delayInR.data(), wetL, wetR,
                                         numSamples, timeline.getCurrentBpm(), p.delayMix, p.delaySync);

        // Bass Mono-Tightening (< 160 Hz Side HPF) keeps low-end reverb focused & mono-compatible
        for (int i = 0; i < numSamples; ++i)
        {
            const float mid  = 0.5f * (wetL[i] + wetR[i]);
            const float side = wetSideHpf.processSample(0.5f * (wetL[i] - wetR[i]));
            wetL[i] = mid + side;
            wetR[i] = mid - side;
        }

        static constexpr std::array<float, 4> kBandRelThreshold { 0.36f, 0.32f, 0.28f, 0.24f };

        for (int i = 0; i < numSamples; ++i)
        {
            const float preL = wetL[i];
            const float preR = wetR[i];

            const float wetPower = 0.5f * (preL * preL + preR * preR);
            wetBroadbandPowerEnv = wetPower + broadbandEnvCoeff * (wetBroadbandPowerEnv - wetPower);
            const float broadbandRms = std::sqrt(std::max(0.0f, wetBroadbandPowerEnv));

            float cutSumL = 0.0f;
            float cutSumR = 0.0f;

            for (size_t b = 0; b < 4; ++b)
            {
                const float bL = deMudDetector[b][0].processSample(preL);
                const float bR = deMudDetector[b][1].processSample(preR);
                const float bandPower = 0.5f * (bL * bL + bR * bR);

                const float c = (bandPower > deMudPowerEnv[b]) ? deMudAttackCoeff : deMudReleaseCoeff;
                deMudPowerEnv[b] = bandPower + c * (deMudPowerEnv[b] - bandPower);
                const float bandRms = std::sqrt(std::max(0.0f, deMudPowerEnv[b]));

                const float adaptiveThresh = std::max(kDeMudNoiseFloor, kBandRelThreshold[b] * broadbandRms);
                float grDb = 0.0f;
                if (p.deMudAmount > 0.001f && bandRms > adaptiveThresh * 0.7f)
                {
                    const float overDb = fastGainToDb(bandRms / adaptiveThresh);
                    grDb = computeSoftKneeGrDb(overDb, 0.75f * p.deMudAmount, kDeMudKneeDb, 3.0f);
                }
                accum.bandGrDb[b] = std::min(accum.bandGrDb[b], grDb);

                if (grDb < -1e-4f)
                {
                    const float cutFactor = 1.0f - fastDbToGain(grDb);
                    cutSumL += bL * cutFactor;
                    cutSumR += bR * cutFactor;
                }
            }

            wetL[i] = preL - cutSumL;
            wetR[i] = preR - cutSumR;
        }

        rideGainSmooth.setTargetValue(fastDbToGain(juce::jlimit(-12.0f, 9.0f, activeRiderDb)));

        if (p.wetBusMode)
        {
            dryMixGainSmooth.setTargetValue(0.0f);
            wetMixGainSmooth.setTargetValue(1.0f);
        }
        else
        {
            const float mixRad = p.wetMix * juce::MathConstants<float>::halfPi;
            dryMixGainSmooth.setTargetValue(std::cos(mixRad));
            wetMixGainSmooth.setTargetValue(std::sin(mixRad));
        }

        float* outPtrL = ioBuffer.getWritePointer(0, startSample);
        float* outPtrR = (outCh > 1) ? ioBuffer.getWritePointer(1, startSample) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            const float dL = dryL[i];
            const float dR = dryR[i];

            const float dryPower = 0.5f * (dL * dL + dR * dR);
            const float dc = (dryPower > duckPowerEnv) ? duckAttackCoeff : duckReleaseCoeff;
            duckPowerEnv = dryPower + dc * (duckPowerEnv - dryPower);
            const float duckRms = std::sqrt(std::max(0.0f, duckPowerEnv));

            float duckDb = 0.0f;
            if (p.leadDuck > 0.001f && duckRms > kDuckGateLinear)
            {
                const float overDb = fastGainToDb(duckRms) - kDuckThresholdDb;
                duckDb = computeSoftKneeGrDb(overDb, 0.65f * p.leadDuck, kDuckKneeDb, 9.0f);
            }
            accum.maxDuckGrDb = std::min(accum.maxDuckGrDb, duckDb);

            const float duckGain = (duckDb < -1e-4f) ? fastDbToGain(duckDb) : 1.0f;
            const float rideGain = rideGainSmooth.getNextValue();

            // Continuous 6-stage 2x polyphase oversampled soft safety limiter (warm state, zero transient lag)
            const float procWetL = safetyLimiter[0].processSample(wetDcBlocker[0].processSample(wetL[i] * duckGain * rideGain));
            const float procWetR = safetyLimiter[1].processSample(wetDcBlocker[1].processSample(wetR[i] * duckGain * rideGain));

            const float dryAmp = dryMixGainSmooth.getNextValue();
            const float wetAmp = wetMixGainSmooth.getNextValue();
            const float activeL = dL * dryAmp + procWetL * wetAmp;
            const float activeR = dR * dryAmp + procWetR * wetAmp;

            const float activeMix = bypassMixSmooth.getNextValue();
            const float outL = dL * (1.0f - activeMix) + activeL * activeMix;
            const float outR = dR * (1.0f - activeMix) + activeR * activeMix;

            if (outPtrR != nullptr)
            {
                outPtrL[i] = outL;
                outPtrR[i] = outR;
                accum.outPeakL = std::max(accum.outPeakL, std::abs(outL));
                accum.outPeakR = std::max(accum.outPeakR, std::abs(outR));
            }
            else
            {
                const float monoOut = 0.5f * (outL + outR);
                outPtrL[i] = monoOut;
                const float monoAbs = std::abs(monoOut);
                accum.outPeakL = std::max(accum.outPeakL, monoAbs);
                accum.outPeakR = std::max(accum.outPeakR, monoAbs);
            }
        }
    }

    static float linearPeakToDb(float peak) noexcept
    {
        return (peak > 1.0e-3f) ? std::max(-60.0f, 20.0f * std::log10(peak)) : -60.0f;
    }

    float calcCoeff(double timeSec) const noexcept
    {
        return static_cast<float>(std::exp(-1.0 / (std::max(0.0005, timeSec) * sampleRate)));
    }

    double sampleRate = 48000.0;
    int maxPreDelaySamples = 0;
    bool prepared = false;
    bool needsSmootherSnap = true;
    bool wasFullyBypassed = false;
    float cachedHpfHz = -1.0f;
    float cachedHiShelfDb = -999.0f;

    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> roomBuffer;
    juce::AudioBuffer<float> irRoomBuffer;
    juce::AudioBuffer<float> hallBuffer;
    juce::AudioBuffer<float> plateBuffer;
    juce::AudioBuffer<float> wetBuffer;

    std::array<TptHighPass, 2> preHpf;
    std::array<TptHighShelf, 2> preHiShelf;
    std::array<Tdf2Biquad, 2> deEssDetectorBp;
    std::array<std::array<Tdf2Biquad, 2>, 4> deMudDetector;
    std::array<DcBlocker, 2> wetDcBlocker;
    std::array<Polyphase2xSoftLimiter, 2> safetyLimiter;
    TptHighPass wetSideHpf;
    float inputRollLpCoeff = 0.13f;
    std::array<float, 2> inputRollState {};

    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> preDelayLine { 32768 };
    StageRoomEngine stageRoom;
    ModulatedFdnHall hallFdn;
    DattorroPlateEngine plateEngine;
    StereoDelayEngine stereoDelay;
    ShimmerEngine shimmerEngine;
    ConvolutionStageEngine convolutionStage;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> hpfHzSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> hiShelfDbSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> roomGainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> hallGainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dryMixGainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetMixGainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> rideGainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> preDelaySmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassMixSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> plateXfadeSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> irXfadeSmooth;

    float deEssEnv = 0.0f;
    float duckPowerEnv = 0.0f;
    float wetBroadbandPowerEnv = 0.0f;
    float riderPowerEnv = 0.0f;
    std::array<float, 4> deMudPowerEnv {};

    float deEssAttackCoeff = 0.9f, deEssReleaseCoeff = 0.99f;
    float duckAttackCoeff  = 0.9f, duckReleaseCoeff  = 0.99f;
    float deMudAttackCoeff = 0.9f, deMudReleaseCoeff = 0.99f;
    float broadbandEnvCoeff = 0.99f;
    float riderAttackCoeff = 0.99f, riderReleaseCoeff = 0.995f;
};

} // namespace spaceweave
