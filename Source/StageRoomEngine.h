#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>
#include "ModulatedFdnHall.h"

namespace spaceweave
{

// ============================================================================
// Bespoke Scoring Stage Room Engine (Replaces legacy Freeverb juce::Reverb)
// - 16-tap stereo Early Reflection scoring-stage tap matrix (3.6 - 36.9 ms)
// - 4x4 orthogonal Householder Room FDN with prime-snapped delays (14 - 29 ms)
// - Sample-rate-invariant 5.5 kHz bilinear high-shelf absorption
// - Quadrature phasor allpass modulation (0 std::sin calls, 0 HF loop loss)
// - Zero latency, single contiguous buffer layout, strictly allocation-free
// ============================================================================
class StageRoomEngine
{
public:
    static constexpr size_t kNumLines = 4;
    static constexpr size_t kNumErTaps = 16;
    static constexpr double kPiRoom = 3.14159265358979323846;
    static constexpr double kTwoPi  = 6.28318530717958647692;
    static constexpr double kShelfFc = 5500.0;
    static constexpr double kLowFc   = 250.0;

    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const double srScale = sampleRate / 48000.0;

        static constexpr std::array<float, kNumErTaps> kErTimesMs {
            3.6f, 5.1f, 6.9f, 8.8f, 10.7f, 12.9f, 15.2f, 17.6f,
            20.1f, 22.8f, 25.4f, 27.9f, 30.3f, 32.6f, 34.8f, 36.9f
        };
        static constexpr std::array<float, kNumErTaps> kErPan {
            -0.65f, 0.70f, -0.45f, 0.55f, -0.80f, 0.85f, -0.30f, 0.35f,
            -0.75f, 0.75f, -0.50f, 0.60f, -0.85f, 0.80f, -0.40f, 0.45f
        };

        size_t maxErSamp = 64;
        for (size_t t = 0; t < kNumErTaps; ++t)
        {
            const size_t d = static_cast<size_t>(std::max(1L, std::lround(static_cast<double>(kErTimesMs[t]) * 0.001 * sampleRate)));
            erDelays[t] = d;
            maxErSamp = std::max(maxErSamp, d + 8);

            const float sign = (t & 1u) ? -1.0f : 1.0f;
            const float atten = 0.24f * std::pow(1.0f - static_cast<float>(t) / 22.0f, 1.35f);
            const float pan = kErPan[t];
            // Balanced stereo wall reflectivity (symmetric RMS across L & R, alternating polarity)
            erGainL[t] = sign * atten * (0.65f - 0.25f * pan);
            erGainR[t] = -sign * atten * (0.65f + 0.25f * pan);
        }

        size_t eStride = 64;
        while (eStride < maxErSamp)
            eStride <<= 1;
        erStride = eStride;
        erMask   = eStride - 1;
        erStorage.assign(2 * erStride, 0.0f);
        erWriteIdx = 0;

        // 2-stage stereo ER micro-diffuser (multiplies 16 ER taps into 64+ velvet reflections)
        static constexpr std::array<float, 4> kErDiffMs { 2.1f, 4.7f, 2.5f, 5.3f };
        size_t maxErDiff = 32;
        for (size_t d = 0; d < 4; ++d)
        {
            erDiffDelays[d] = static_cast<size_t>(std::max(2L, std::lround(static_cast<double>(kErDiffMs[d]) * 0.001 * sampleRate)));
            maxErDiff = std::max(maxErDiff, erDiffDelays[d] + 8);
        }
        size_t edStride = 64;
        while (edStride < maxErDiff)
            edStride <<= 1;
        erDiffStride = edStride;
        erDiffMask   = edStride - 1;
        erDiffStorage.assign(4 * erDiffStride, 0.0f);
        erDiffWriteIdx.fill(0);

        static constexpr std::array<int, kNumLines> kBasePrimes48k { 701, 887, 1123, 1399 };
        static constexpr std::array<double, kNumLines> kLfoRatesHz { 0.31, 0.43, 0.59, 0.71 };

        std::array<int, kNumLines> chosen {};
        size_t maxNeed = 128;
        for (size_t k = 0; k < kNumLines; ++k)
        {
            const int scaled = static_cast<int>(std::lround(static_cast<double>(kBasePrimes48k[k]) * srScale));
            const int primeD = detail::nearestDistinctPrime(scaled, chosen, k);
            chosen[k] = primeD;
            delayInt[k] = static_cast<size_t>(primeD);
            delayFloat[k] = static_cast<float>(primeD);
            maxNeed = std::max(maxNeed, static_cast<size_t>(primeD + 16));

            const double inc = kTwoPi * kLfoRatesHz[k] / sampleRate;
            lfoCosInc[k] = std::cos(inc);
            lfoSinInc[k] = std::sin(inc);
        }
        resetLfoPhases();

        size_t stride = 128;
        while (stride < maxNeed)
            stride <<= 1;
        lineStride = stride;
        lineMask   = stride - 1;
        delayStorage.assign(kNumLines * lineStride, 0.0f);
        writeIndices.fill(0);

        shelfK  = std::tan(kPiRoom * std::min(kShelfFc, sampleRate * 0.42) / sampleRate);
        shelfA1 = static_cast<float>((shelfK - 1.0) / (shelfK + 1.0));
        lowShelfK = std::tan(kPiRoom * std::min(kLowFc, sampleRate * 0.25) / sampleRate);
        lowShelfA1 = static_cast<float>((lowShelfK - 1.0) / (lowShelfK + 1.0));
        coeffSmoothAlpha = static_cast<float>(1.0 - std::exp(-1.0 / (0.015 * sampleRate)));

        cachedRt60 = -1.0f;
        cachedDamp = -1.0f;
        cachedLfMult = -1.0f;
        setParameters(1.05f, 0.55f, 0.86f, 0.72f, 0.55f);
        for (size_t k = 0; k < kNumLines; ++k)
        {
            shelfB0Cur[k] = shelfB0Tgt[k];
            shelfB1Cur[k] = shelfB1Tgt[k];
            lowB0Cur[k]   = lowB0Tgt[k];
            lowB1Cur[k]   = lowB1Tgt[k];
        }
        reset();
    }

    void reset() noexcept
    {
        std::fill(erStorage.begin(), erStorage.end(), 0.0f);
        std::fill(erDiffStorage.begin(), erDiffStorage.end(), 0.0f);
        std::fill(delayStorage.begin(), delayStorage.end(), 0.0f);
        erWriteIdx = 0;
        erDiffWriteIdx.fill(0);
        writeIndices.fill(0);
        shelfX1.fill(0.0f);
        shelfY1.fill(0.0f);
        lowX1.fill(0.0f);
        lowY1.fill(0.0f);
        loopApX1.fill(0.0f);
        loopApY1.fill(0.0f);
        erAirState.fill(0.0f);
        resetLfoPhases();
        ditherSign = 1.0f;

        bool coeffsOk = true;
        for (size_t k = 0; k < kNumLines; ++k)
        {
            if (!std::isfinite(shelfB0Tgt[k]) || !std::isfinite(shelfB1Tgt[k])
             || !std::isfinite(lowB0Tgt[k]) || !std::isfinite(lowB1Tgt[k]))
            {
                coeffsOk = false;
                break;
            }
        }
        if (!coeffsOk)
        {
            cachedRt60 = -1.0f;
            cachedDamp = -1.0f;
            cachedLfMult = -1.0f;
            setParameters(1.05f, 0.55f, widthTarget, 0.72f, depthTarget);
        }
        for (size_t k = 0; k < kNumLines; ++k)
        {
            shelfB0Cur[k] = shelfB0Tgt[k];
            shelfB1Cur[k] = shelfB1Tgt[k];
            lowB0Cur[k]   = lowB0Tgt[k];
            lowB1Cur[k]   = lowB1Tgt[k];
        }
    }

    void setParameters(float rt60Seconds, float hfDamping, float stereoWidth = 0.86f,
                       float lfDecayMult = 0.72f, float erToTailDepth = 0.55f) noexcept
    {
        const float safeRt60  = std::isfinite(rt60Seconds)   ? rt60Seconds   : 1.05f;
        const float safeDamp  = std::isfinite(hfDamping)     ? hfDamping     : 0.55f;
        const float safeWidth = std::isfinite(stereoWidth)   ? stereoWidth   : 0.86f;
        const float safeLf    = std::isfinite(lfDecayMult)   ? lfDecayMult   : 0.72f;
        const float safeDepth = std::isfinite(erToTailDepth) ? erToTailDepth : 0.55f;

        widthTarget = std::clamp(safeWidth, 0.0f, 1.0f);
        depthTarget = std::clamp(safeDepth, 0.0f, 1.0f);
        if (std::abs(safeRt60 - cachedRt60) < 1e-4f
         && std::abs(safeDamp - cachedDamp) < 1e-4f
         && std::abs(safeLf   - cachedLfMult) < 1e-4f)
            return;

        cachedRt60   = safeRt60;
        cachedDamp   = safeDamp;
        cachedLfMult = safeLf;

        const double rt60   = std::clamp(static_cast<double>(safeRt60), 0.20, 3.0);
        const double damp   = std::clamp(static_cast<double>(safeDamp), 0.0, 0.95);
        const double lfMult = std::clamp(static_cast<double>(safeLf), 0.30, 1.00);
        const double hfRt60 = std::max(0.08, rt60 * (1.00 - 0.72 * damp));
        const double lfRt60 = std::max(0.10, rt60 * lfMult);
        const double invKp1    = 1.0 / (shelfK + 1.0);
        const double invLowKp1 = 1.0 / (lowShelfK + 1.0);

        for (size_t k = 0; k < kNumLines; ++k)
        {
            const double dSec = static_cast<double>(delayFloat[k]) / sampleRate;
            const double gDc = std::min(0.9985, std::pow(10.0, -3.0 * dSec / rt60));
            const double gHf = std::min(gDc,    std::pow(10.0, -3.0 * dSec / hfRt60));
            const double alpha = gHf / std::max(1e-6, gDc);

            shelfB0Tgt[k] = static_cast<float>(gDc * (shelfK + alpha) * invKp1);
            shelfB1Tgt[k] = static_cast<float>(gDc * (shelfK - alpha) * invKp1);

            const double gLf = std::min(gDc, std::pow(10.0, -3.0 * dSec / lfRt60));
            const double beta = gLf / std::max(1e-6, gDc);
            lowB0Tgt[k] = static_cast<float>((beta * lowShelfK + 1.0) * invLowKp1);
            lowB1Tgt[k] = static_cast<float>((beta * lowShelfK - 1.0) * invLowKp1);
        }
    }

    static inline void applyHouseholder4(std::array<float, kNumLines>& v) noexcept
    {
        const float halfSum = 0.5f * (v[0] + v[1] + v[2] + v[3]);
        v[0] = halfSum - v[0];
        v[1] = halfSum - v[1];
        v[2] = halfSum - v[2];
        v[3] = halfSum - v[3];
    }

    void processStereo(float* left, float* right, int numSamples) noexcept
    {
        if (left == nullptr || right == nullptr || numSamples <= 0 || delayStorage.empty())
            return;

        const float a1 = shelfA1;
        const float lowA1 = lowShelfA1;
        const float smoothA = coeffSmoothAlpha;
        const float width = widthTarget;
        // Front-to-back Depth control: 0 = close/early-reflection dominant, 1 = deep/late-tail dominant
        const float erMix   = 0.85f - 0.55f * depthTarget;
        const float tailMix = 0.35f + 0.65f * depthTarget;
        // Distance-dependent air absorption on Early Reflections (higher depth = softer HF transients)
        const float airCutoffHz = 14000.0f - 9500.0f * depthTarget; // 14 kHz close -> 4.5 kHz deep
        const float airLp = static_cast<float>(std::exp(-kTwoPi * static_cast<double>(airCutoffHz) / sampleRate));
        const float oneMinusAir = 1.0f - airLp;
        float* erBufL = erStorage.data();
        float* erBufR = erStorage.data() + erStride;

        for (int i = 0; i < numSamples; ++i)
        {
            ditherSign = -ditherSign;
            const float antiDenorm = ditherSign * 1.0e-18f;

            const float inL = left[i] + antiDenorm;
            const float inR = right[i] - antiDenorm;

            erBufL[erWriteIdx] = inL;
            erBufR[erWriteIdx] = inR;

            // True-stereo 4-path Early Reflection matrix (L->L, L->R, R->L, R->R):
            // Earliest wall reflections preserve input panning (80% same-side / 20% cross-wall),
            // progressively diffusing to 50/50 by tap 16 for authentic orchestral stage seating.
            float erOutL = 0.0f;
            float erOutR = 0.0f;
            for (size_t t = 0; t < kNumErTaps; ++t)
            {
                const size_t ri = (erWriteIdx - erDelays[t]) & erMask;
                const float sL = erBufL[ri];
                const float sR = erBufR[ri];
                const float cross  = 0.16f + 0.34f * (static_cast<float>(t) / static_cast<float>(kNumErTaps - 1));
                const float direct = 1.0f - cross;
                erOutL += (sL * direct + sR * cross) * erGainL[t];
                erOutR += (sR * direct + sL * cross) * erGainR[t];
            }
            erWriteIdx = (erWriteIdx + 1) & erMask;

            // Apply distance-dependent air-absorption LPF + 2-stage micro-diffusion to Early Reflections
            erAirState[0] = oneMinusAir * erOutL + airLp * erAirState[0];
            erAirState[1] = oneMinusAir * erOutR + airLp * erAirState[1];
            erOutL = processErDiffuser(0, erAirState[0], 0.45f);
            erOutL = processErDiffuser(1, erOutL,        0.42f);
            erOutR = processErDiffuser(2, erAirState[1], 0.45f);
            erOutR = processErDiffuser(3, erOutR,        0.42f);

            std::array<float, kNumLines> tapped {};
            for (size_t k = 0; k < kNumLines; ++k)
            {
                const double c = lfoCos[k];
                const double s = lfoSin[k];
                const double cNext = c * lfoCosInc[k] - s * lfoSinInc[k];
                const double sNext = s * lfoCosInc[k] + c * lfoSinInc[k];
                lfoCos[k] = cNext;
                lfoSin[k] = sNext;

                const float* linePtr = delayStorage.data() + k * lineStride;
                const size_t wi = writeIndices[k];
                const size_t ri = (wi - delayInt[k]) & lineMask;
                const float raw = linePtr[ri];

                const float apCoeff = 0.35f + 0.20f * static_cast<float>(sNext);
                const float apOut = apCoeff * (raw - loopApY1[k]) + loopApX1[k];
                loopApX1[k] = raw;
                loopApY1[k] = apOut;

                shelfB0Cur[k] += smoothA * (shelfB0Tgt[k] - shelfB0Cur[k]);
                shelfB1Cur[k] += smoothA * (shelfB1Tgt[k] - shelfB1Cur[k]);
                lowB0Cur[k]   += smoothA * (lowB0Tgt[k]   - lowB0Cur[k]);
                lowB1Cur[k]   += smoothA * (lowB1Tgt[k]   - lowB1Cur[k]);

                const float yHf = shelfB0Cur[k] * apOut + shelfB1Cur[k] * shelfX1[k] - a1 * shelfY1[k];
                shelfX1[k] = apOut;
                shelfY1[k] = yHf;

                const float yShelf = lowB0Cur[k] * yHf + lowB1Cur[k] * lowX1[k] - lowA1 * lowY1[k];
                lowX1[k] = yHf;
                lowY1[k] = yShelf;
                tapped[k] = yShelf;
            }

            std::array<float, kNumLines> mixed = tapped;
            applyHouseholder4(mixed);

            const float feedL = 0.38f * (inL + erOutL);
            const float feedR = 0.38f * (inR + erOutR);
            mixed[0] += feedL;
            mixed[1] += feedR;
            mixed[2] -= feedL;
            mixed[3] -= feedR;

            for (size_t k = 0; k < kNumLines; ++k)
            {
                const size_t wi = writeIndices[k];
                delayStorage[k * lineStride + wi] = mixed[k];
                writeIndices[k] = (wi + 1) & lineMask;
            }

            const float tailL = 0.55f * (tapped[0] - tapped[2] + 0.30f * tapped[1]);
            const float tailR = 0.55f * (tapped[1] - tapped[3] + 0.30f * tapped[2]);
            const float rawL  = erMix * erOutL + tailMix * tailL;
            const float rawR  = erMix * erOutR + tailMix * tailR;

            const float mid  = 0.5f * (rawL + rawR);
            const float side = 0.5f * (rawL - rawR) * width;
            left[i]  = mid + side;
            right[i] = mid - side;
        }

        for (size_t k = 0; k < kNumLines; ++k)
        {
            const double normSq = lfoCos[k] * lfoCos[k] + lfoSin[k] * lfoSin[k];
            if (std::isfinite(normSq) && normSq > 1e-12)
            {
                const double invNorm = 1.0 / std::sqrt(normSq);
                lfoCos[k] *= invNorm;
                lfoSin[k] *= invNorm;
            }
            else
            {
                lfoCos[k] = 1.0;
                lfoSin[k] = 0.0;
            }
        }
    }

    bool isFinite() const noexcept
    {
        for (size_t k = 0; k < kNumLines; ++k)
        {
            if (!std::isfinite(shelfX1[k]) || !std::isfinite(shelfY1[k])
             || !std::isfinite(lowX1[k]) || !std::isfinite(lowY1[k])
             || !std::isfinite(loopApX1[k]) || !std::isfinite(loopApY1[k])
             || !std::isfinite(shelfB0Cur[k]) || !std::isfinite(shelfB1Cur[k])
             || !std::isfinite(lowB0Cur[k]) || !std::isfinite(lowB1Cur[k])
             || !std::isfinite(lfoCos[k]) || !std::isfinite(lfoSin[k]))
                return false;
        }
        return true;
    }

    const std::array<size_t, kNumLines>& getPrimeDelayLengths() const noexcept { return delayInt; }

private:
    void resetLfoPhases() noexcept
    {
        for (size_t k = 0; k < kNumLines; ++k)
        {
            const double p0 = static_cast<double>(k) * 1.57079632679;
            lfoCos[k] = std::cos(p0);
            lfoSin[k] = std::sin(p0);
        }
    }

    inline float processErDiffuser(size_t idx, float x, float g) noexcept
    {
        float* buf = erDiffStorage.data() + idx * erDiffStride;
        const size_t wi = erDiffWriteIdx[idx];
        const size_t ri = (wi - erDiffDelays[idx]) & erDiffMask;
        const float d = buf[ri];
        const float v = x + g * d;
        buf[wi] = v;
        erDiffWriteIdx[idx] = (wi + 1) & erDiffMask;
        return d - g * v;
    }
    double sampleRate = 48000.0;
    double shelfK = 0.376;
    float shelfA1 = -0.45f;
    double lowShelfK = 0.0163;
    float lowShelfA1 = -0.968f;
    float coeffSmoothAlpha = 0.0014f;
    float widthTarget = 0.86f;
    float depthTarget = 0.55f;
    float cachedRt60 = -1.0f;
    float cachedDamp = -1.0f;
    float cachedLfMult = -1.0f;
    float ditherSign = 1.0f;

    std::vector<float> erStorage;
    size_t erStride = 2048;
    size_t erMask   = 2047;
    size_t erWriteIdx = 0;
    std::array<size_t, kNumErTaps> erDelays {};
    std::array<float,  kNumErTaps> erGainL {};
    std::array<float,  kNumErTaps> erGainR {};

    std::vector<float> erDiffStorage;
    size_t erDiffStride = 256;
    size_t erDiffMask   = 255;
    std::array<size_t, 4> erDiffDelays {};
    std::array<size_t, 4> erDiffWriteIdx {};

    std::vector<float> delayStorage;
    size_t lineStride = 2048;
    size_t lineMask   = 2047;
    std::array<size_t, kNumLines> writeIndices {};
    std::array<size_t, kNumLines> delayInt {};
    std::array<float,  kNumLines> delayFloat {};

    std::array<double, kNumLines> lfoCos {}, lfoSin {}, lfoCosInc {}, lfoSinInc {};
    std::array<float, kNumLines> shelfB0Tgt {}, shelfB1Tgt {}, shelfB0Cur {}, shelfB1Cur {};
    std::array<float, kNumLines> lowB0Tgt {}, lowB1Tgt {}, lowB0Cur {}, lowB1Cur {};
    std::array<float, kNumLines> shelfX1 {}, shelfY1 {}, lowX1 {}, lowY1 {}, loopApX1 {}, loopApY1 {};
    std::array<float, 2> erAirState {};
};

} // namespace spaceweave
