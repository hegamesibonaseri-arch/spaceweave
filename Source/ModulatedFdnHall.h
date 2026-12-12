#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace spaceweave
{

namespace detail
{
inline bool isPrimeInt(int n) noexcept
{
    if (n < 2) return false;
    if ((n & 1) == 0) return n == 2;
    for (int d = 3; d * d <= n; d += 2)
        if ((n % d) == 0)
            return false;
    return true;
}

template <size_t N>
inline int nearestDistinctPrime(int target, const std::array<int, N>& existing, size_t count) noexcept
{
    const int base = std::max(17, target);
    for (int offset = 0; offset < 4096; ++offset)
    {
        const int candidates[2] = { base + offset, base - offset };
        for (int cand : candidates)
        {
            if (cand < 17 || !isPrimeInt(cand))
                continue;
            bool duplicate = false;
            for (size_t i = 0; i < count; ++i)
            {
                if (existing[i] == cand) { duplicate = true; break; }
            }
            if (!duplicate)
                return cand;
        }
    }
    return base | 1;
}
} // namespace detail

// ============================================================================
// Calibrated 8x8 Modulated Feedback Delay Network (FDN) Orchestral Hall (v4)
// - Distinct prime delay lines snapped dynamically at ANY sample rate (44.1-192k)
// - Single contiguous flat delay storage for L1/L2 cache locality
// - Zero std::sin() per sample: 8 quadrature phasor LFOs with periodic renorm
// - Inside feedback loop: prime integer delay + unity-magnitude modulated 1st-order
//   allpass (0 dB HF droop, zero integer-boundary clicks) + sample-rate-invariant
//   6.5 kHz bilinear high-shelf absorption
// - Outside feedback loop: modulated 4-point Hermite output taps for stereo bloom
// - Alternating +/-1e-18f anti-denormal dither + non-finite state health check
// ============================================================================
class ModulatedFdnHall
{
public:
    static constexpr size_t kNumLines = 8;
    static constexpr float  kInvSqrt8 = 0.35355339059327376f;
    static constexpr double kPiHall   = 3.14159265358979323846;
    static constexpr double kTwoPi    = 6.28318530717958647692;
    static constexpr double kShelfFc  = 6500.0; // Acoustic HF reference crossover (Hz)
    static constexpr double kLowFc    = 250.0;  // Acoustic LF damping crossover (Hz)

    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const double srScale = sampleRate / 48000.0;

        static constexpr std::array<int, kNumLines> kBasePrimes48k {
            1487, 1747, 2029, 2341, 2689, 3049, 3457, 3911
        };
        static constexpr std::array<double, kNumLines> kLfoRatesHz {
            0.17, 0.23, 0.29, 0.37, 0.41, 0.47, 0.53, 0.59
        };
        static constexpr std::array<double, kNumLines> kWanderRatesHz {
            0.071, 0.083, 0.097, 0.109, 0.121, 0.133, 0.147, 0.161
        };
        static constexpr std::array<float, kNumLines> kBaseModExcursion {
            5.0f, 5.6f, 6.2f, 6.8f, 7.4f, 8.0f, 8.6f, 9.2f
        };

        std::array<int, kNumLines> chosenPrimes {};
        size_t maxNeeded = 256;

        for (size_t k = 0; k < kNumLines; ++k)
        {
            const int scaled = static_cast<int>(std::lround(static_cast<double>(kBasePrimes48k[k]) * srScale));
            const int primeD = detail::nearestDistinctPrime(scaled, chosenPrimes, k);
            chosenPrimes[k] = primeD;
            nominalDelayInt[k] = static_cast<size_t>(primeD);
            nominalDelaySamples[k] = static_cast<float>(primeD);
            modExcursionSamples[k] = kBaseModExcursion[k] * static_cast<float>(srScale);

            const size_t needed = static_cast<size_t>(primeD + static_cast<int>(std::ceil(modExcursionSamples[k] * 2.0f)) + 32);
            maxNeeded = std::max(maxNeeded, needed);

            const double inc = kTwoPi * kLfoRatesHz[k] / sampleRate;
            lfoCosInc[k] = std::cos(inc);
            lfoSinInc[k] = std::sin(inc);

            const double wInc = kTwoPi * kWanderRatesHz[k] / sampleRate;
            wanderCosInc[k] = std::cos(wInc);
            wanderSinInc[k] = std::sin(wInc);
        }
        resetLfoPhases();

        // Single contiguous power-of-2-stride buffer for all 8 FDN lines
        size_t stride = 256;
        while (stride < maxNeeded)
            stride <<= 1;
        lineStride = stride;
        lineMask   = stride - 1;
        delayStorage.assign(kNumLines * lineStride, 0.0f);
        writeIndices.fill(0);

        // Prepare 8 prime-snapped stereo input allpass diffusers (4 per channel) for velvet transient onset
        static constexpr std::array<int, 8> kDiffPrimes48k { 89, 149, 251, 379, 103, 173, 283, 419 };
        std::array<int, 8> chosenDiffs {};
        size_t maxDiffNeed = 64;
        for (size_t d = 0; d < 8; ++d)
        {
            const int scaled = static_cast<int>(std::lround(static_cast<double>(kDiffPrimes48k[d]) * srScale));
            const int primeD = detail::nearestDistinctPrime(scaled, chosenDiffs, d);
            chosenDiffs[d] = primeD;
            diffDelays[d] = static_cast<size_t>(primeD);
            maxDiffNeed = std::max(maxDiffNeed, static_cast<size_t>(primeD + 16));
        }
        size_t dStride = 64;
        while (dStride < maxDiffNeed)
            dStride <<= 1;
        diffStride = dStride;
        diffMask   = dStride - 1;
        diffStorage.assign(8 * diffStride, 0.0f);
        diffWriteIdx.fill(0);

        // Precompute bilinear high-shelf (6.5 kHz) and low-shelf (250 Hz) warping constants
        shelfK = std::tan(kPiHall * std::min(kShelfFc, sampleRate * 0.42) / sampleRate);
        shelfA1 = static_cast<float>((shelfK - 1.0) / (shelfK + 1.0));
        lowShelfK = std::tan(kPiHall * std::min(kLowFc, sampleRate * 0.25) / sampleRate);
        lowShelfA1 = static_cast<float>((lowShelfK - 1.0) / (lowShelfK + 1.0));

        coeffSmoothAlpha = static_cast<float>(1.0 - std::exp(-1.0 / (0.015 * sampleRate)));
        cachedRt60 = -1.0f;
        cachedDamp = -1.0f;
        cachedLfMult = -1.0f;

        setParameters(2.60f, 0.34f, 0.65f, 1.0f, 0.72f, 0.62f);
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
        std::fill(delayStorage.begin(), delayStorage.end(), 0.0f);
        std::fill(diffStorage.begin(), diffStorage.end(), 0.0f);
        writeIndices.fill(0);
        diffWriteIdx.fill(0);
        shelfX1.fill(0.0f);
        shelfY1.fill(0.0f);
        lowX1.fill(0.0f);
        lowY1.fill(0.0f);
        loopApX1.fill(0.0f);
        loopApY1.fill(0.0f);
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
            setParameters(2.60f, 0.34f, modDepthTarget, widthTarget, 0.72f, diffGainTarget);
        }
        for (size_t k = 0; k < kNumLines; ++k)
        {
            shelfB0Cur[k] = shelfB0Tgt[k];
            shelfB1Cur[k] = shelfB1Tgt[k];
            lowB0Cur[k]   = lowB0Tgt[k];
            lowB1Cur[k]   = lowB1Tgt[k];
        }
    }

    // Calibrates exact sample-rate-invariant RT60, 6.5 kHz HF shelf, 250 Hz LF damping shelf, and input diffusion.
    void setParameters(float rt60Seconds, float hfDamping, float modDepth = 0.65f, float stereoWidth = 1.0f,
                       float lfDecayMult = 0.72f, float diffusion = 0.62f, bool freeze = false) noexcept
    {
        const float safeRt60  = std::isfinite(rt60Seconds) ? rt60Seconds : 2.60f;
        const float safeDamp  = std::isfinite(hfDamping)   ? hfDamping   : 0.34f;
        const float safeMod   = std::isfinite(modDepth)    ? modDepth    : 0.65f;
        const float safeWidth = std::isfinite(stereoWidth) ? stereoWidth : 1.0f;
        const float safeLf    = std::isfinite(lfDecayMult) ? lfDecayMult : 0.72f;
        const float safeDiff  = std::isfinite(diffusion)   ? diffusion   : 0.62f;

        modDepthTarget = std::clamp(safeMod, 0.0f, 1.0f);
        widthTarget    = std::clamp(safeWidth, 0.0f, 1.0f);
        diffGainTarget = std::clamp(safeDiff, 0.20f, 0.85f);
        freezeActive   = freeze;

        if (std::abs(safeRt60 - cachedRt60) < 1e-4f
         && std::abs(safeDamp - cachedDamp) < 1e-4f
         && std::abs(safeLf   - cachedLfMult) < 1e-4f
         && freeze == cachedFreeze)
            return;

        cachedRt60   = safeRt60;
        cachedDamp   = safeDamp;
        cachedLfMult = safeLf;
        cachedFreeze = freeze;

        const double rt60   = freeze ? 120.0 : std::clamp(static_cast<double>(safeRt60), 0.25, 8.0);
        const double damp   = freeze ? 0.05  : std::clamp(static_cast<double>(safeDamp), 0.0, 0.95);
        const double lfMult = freeze ? 0.98  : std::clamp(static_cast<double>(safeLf), 0.30, 1.00);
        const double hfRt60 = std::max(0.10, rt60 * (1.00 - 0.72 * damp));
        const double lfRt60 = std::max(0.12, rt60 * lfMult);

        const double invKp1    = 1.0 / (shelfK + 1.0);
        const double invLowKp1 = 1.0 / (lowShelfK + 1.0);
        for (size_t k = 0; k < kNumLines; ++k)
        {
            const double dSec = static_cast<double>(nominalDelaySamples[k]) / sampleRate;
            const double gDc = std::min(0.9995, std::pow(10.0, -3.0 * dSec / rt60));
            const double gHf = std::min(gDc,    std::pow(10.0, -3.0 * dSec / hfRt60));
            const double alpha = gHf / std::max(1e-6, gDc);

            shelfB0Tgt[k] = static_cast<float>(gDc * (shelfK + alpha) * invKp1);
            shelfB1Tgt[k] = static_cast<float>(gDc * (shelfK - alpha) * invKp1);

            // Unit-DC-relative low-shelf attenuation so lows decay at lfRt60 while mids stay at gDc
            const double gLf = std::min(gDc, std::pow(10.0, -3.0 * dSec / lfRt60));
            const double beta = gLf / std::max(1e-6, gDc); // <= 1.0
            lowB0Tgt[k] = static_cast<float>((beta * lowShelfK + 1.0) * invLowKp1);
            lowB1Tgt[k] = static_cast<float>((beta * lowShelfK - 1.0) * invLowKp1);
        }
    }

    static inline void applyHadamard8(std::array<float, kNumLines>& v) noexcept
    {
        for (size_t i = 0; i < 8; i += 2)
        {
            const float a = v[i], b = v[i + 1];
            v[i] = a + b; v[i + 1] = a - b;
        }
        for (size_t i = 0; i < 8; i += 4)
        {
            const float a0 = v[i],     b0 = v[i + 2];
            const float a1 = v[i + 1], b1 = v[i + 3];
            v[i] = a0 + b0; v[i + 2] = a0 - b0;
            v[i + 1] = a1 + b1; v[i + 3] = a1 - b1;
        }
        for (size_t i = 0; i < 4; ++i)
        {
            const float a = v[i], b = v[i + 4];
            v[i] = (a + b) * kInvSqrt8;
            v[i + 4] = (a - b) * kInvSqrt8;
        }
    }

    void processStereo(float* left, float* right, int numSamples) noexcept
    {
        if (left == nullptr || right == nullptr || numSamples <= 0 || delayStorage.empty())
            return;

        const float a1 = shelfA1;
        const float lowA1 = lowShelfA1;
        const float smoothA = coeffSmoothAlpha;
        const float modD = modDepthTarget;
        const float width = widthTarget;
        const float diffG1 = diffGainTarget;
        const float diffG2 = diffGainTarget * 0.92f;

        for (int i = 0; i < numSamples; ++i)
        {
            ditherSign = -ditherSign;
            const float antiDenorm = ditherSign * 1.0e-18f;

            // 1. 4-stage stereo Schroeder input diffusion (Cinematic Rooms / 480L velvet onset)
            float inL = processDiffuser(0, left[i] + antiDenorm, diffG1);
            inL       = processDiffuser(1, inL, diffG2);
            inL       = processDiffuser(2, inL, diffG1 * 0.88f);
            inL       = processDiffuser(3, inL, diffG2 * 0.85f);
            float inR = processDiffuser(4, right[i] - antiDenorm, diffG1);
            inR       = processDiffuser(5, inR, diffG2);
            inR       = processDiffuser(6, inR, diffG1 * 0.88f);
            inR       = processDiffuser(7, inR, diffG2 * 0.85f);

            // 2. Read FDN lines: exact prime integer tap inside loop (0 dB HF loss)
            //    + unity-magnitude modulated 1st-order allpass + 6.5 kHz bilinear high-shelf
            //    AND modulated Hermite output tap outside the feedback loop for stereo bloom.
            std::array<float, kNumLines> loopTapped {};
            std::array<float, kNumLines> outTapped {};

            for (size_t k = 0; k < kNumLines; ++k)
            {
                // Advance dual-rate Spin + Wander quadrature phasor LFOs (organic, non-periodic)
                const double c = lfoCos[k];
                const double s = lfoSin[k];
                const double cNext = c * lfoCosInc[k] - s * lfoSinInc[k];
                const double sNext = s * lfoCosInc[k] + c * lfoSinInc[k];
                lfoCos[k] = cNext;
                lfoSin[k] = sNext;

                const double wc = wanderCos[k];
                const double ws = wanderSin[k];
                const double wcNext = wc * wanderCosInc[k] - ws * wanderSinInc[k];
                const double wsNext = ws * wanderCosInc[k] + wc * wanderSinInc[k];
                wanderCos[k] = wcNext;
                wanderSin[k] = wsNext;

                const float cNextF = static_cast<float>(0.72 * cNext + 0.28 * wcNext);
                const float sNextF = static_cast<float>(0.72 * sNext + 0.28 * wsNext);

                const float* linePtr = delayStorage.data() + k * lineStride;
                const size_t wi = writeIndices[k];

                // Exact prime integer delay read for lossless feedback path
                const size_t riLoop = (wi - nominalDelayInt[k]) & lineMask;
                const float rawLoop = linePtr[riLoop];

                // Unity-magnitude modulated 1st-order allpass inside loop
                const float apCoeff = 0.40f + 0.25f * modD * sNextF;
                const float apOut = apCoeff * (rawLoop - loopApY1[k]) + loopApX1[k];
                loopApX1[k] = rawLoop;
                loopApY1[k] = apOut;

                // Sample-rate-invariant 1st-order bilinear HF (6.5 kHz) + LF (250 Hz) absorption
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
                loopTapped[k] = yShelf;

                // Continuous modulated Hermite output tap outside feedback loop.
                // Always uses the same tap geometry so modDepth -> 0 smoothly reduces excursion
                // to zero without an onset timing jump or brightness discontinuity.
                const float outDelay = std::max(8.0f, nominalDelaySamples[k] * 0.72f + cNextF * modExcursionSamples[k] * modD);
                const float rawOutTap = readHermiteLine(linePtr, wi, outDelay);
                outTapped[k] = 0.5f * (yShelf + rawOutTap * shelfB0Cur[k]);
            }

            // 3. Orthogonal 8x8 Hadamard energy-preserving mixing
            std::array<float, kNumLines> mixed = loopTapped;
            applyHadamard8(mixed);

            // 4. Inject diffused stereo inputs into complementary FDN lines (muted when Freeze is active)
            const float injScale = freezeActive ? 0.0f : 0.50f;
            const float injL = inL * injScale;
            const float injR = inR * injScale;
            mixed[0] += injL;  mixed[1] += injR;
            mixed[2] -= injL;  mixed[3] -= injR;
            mixed[4] += injL;  mixed[5] += injR;
            mixed[6] -= injL;  mixed[7] -= injR;

            // 5. Write back into contiguous circular storage
            for (size_t k = 0; k < kNumLines; ++k)
            {
                const size_t wi = writeIndices[k];
                delayStorage[k * lineStride + wi] = mixed[k];
                writeIndices[k] = (wi + 1) & lineMask;
            }

            // 6. Decorrelated stereo output tap matrix
            const float rawOutL = 0.35355339f * (outTapped[0] - outTapped[2] + outTapped[4] - outTapped[6]
                                               + 0.35f * (outTapped[1] - outTapped[5]));
            const float rawOutR = 0.35355339f * (outTapped[1] - outTapped[3] + outTapped[5] - outTapped[7]
                                               + 0.35f * (outTapped[2] - outTapped[6]));

            const float mid  = 0.5f * (rawOutL + rawOutR);
            const float side = 0.5f * (rawOutL - rawOutR) * width;
            left[i]  = mid + side;
            right[i] = mid - side;
        }

        // Periodic 1-step phasor renormalization per block (prevents amplitude drift)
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

            const double wNormSq = wanderCos[k] * wanderCos[k] + wanderSin[k] * wanderSin[k];
            if (std::isfinite(wNormSq) && wNormSq > 1e-12)
            {
                const double invW = 1.0 / std::sqrt(wNormSq);
                wanderCos[k] *= invW;
                wanderSin[k] *= invW;
            }
            else
            {
                wanderCos[k] = 1.0;
                wanderSin[k] = 0.0;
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

    const std::array<size_t, kNumLines>& getPrimeDelayLengths() const noexcept { return nominalDelayInt; }

private:
    void resetLfoPhases() noexcept
    {
        for (size_t k = 0; k < kNumLines; ++k)
        {
            const double phase0 = std::fmod(static_cast<double>(k) * 2.399963229728653, kTwoPi);
            lfoCos[k] = std::cos(phase0);
            lfoSin[k] = std::sin(phase0);

            const double wPhase0 = std::fmod(static_cast<double>(k) * 1.618033988749895 + 0.7, kTwoPi);
            wanderCos[k] = std::cos(wPhase0);
            wanderSin[k] = std::sin(wPhase0);
        }
    }

    inline float processDiffuser(size_t idx, float x, float g) noexcept
    {
        float* buf = diffStorage.data() + idx * diffStride;
        const size_t wi = diffWriteIdx[idx];
        const size_t ri = (wi - diffDelays[idx]) & diffMask;

        const float d = buf[ri];
        const float v = x + g * d;
        buf[wi] = v;
        diffWriteIdx[idx] = (wi + 1) & diffMask;
        return d - g * v;
    }

    inline float readHermiteLine(const float* buf, size_t wi, float delaySamples) const noexcept
    {
        const int intDelay = static_cast<int>(std::floor(delaySamples));
        const float frac = delaySamples - static_cast<float>(intDelay);

        const size_t i0  = (wi - static_cast<size_t>(intDelay)) & lineMask;
        const size_t im1 = (i0 + 1) & lineMask;
        const size_t i1  = (i0 - 1) & lineMask;
        const size_t i2  = (i0 - 2) & lineMask;

        const float ym1 = buf[im1];
        const float y0  = buf[i0];
        const float y1  = buf[i1];
        const float y2  = buf[i2];

        const float c0 = y0;
        const float c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);

        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    double sampleRate = 48000.0;
    double shelfK = 0.453;
    float shelfA1 = -0.376f;
    double lowShelfK = 0.0163;
    float lowShelfA1 = -0.968f;
    float coeffSmoothAlpha = 0.0014f;
    float modDepthTarget = 0.65f;
    float widthTarget = 1.0f;
    float diffGainTarget = 0.62f;
    float cachedRt60 = -1.0f;
    float cachedDamp = -1.0f;
    float cachedLfMult = -1.0f;
    bool freezeActive = false;
    bool cachedFreeze = false;
    float ditherSign = 1.0f;

    std::vector<float> delayStorage;
    size_t lineStride = 4096;
    size_t lineMask   = 4095;
    std::array<size_t, kNumLines> writeIndices {};
    std::array<size_t, kNumLines> nominalDelayInt {};
    std::array<float,  kNumLines> nominalDelaySamples {};
    std::array<float,  kNumLines> modExcursionSamples {};

    std::array<double, kNumLines> lfoCos {};
    std::array<double, kNumLines> lfoSin {};
    std::array<double, kNumLines> lfoCosInc {};
    std::array<double, kNumLines> lfoSinInc {};
    std::array<double, kNumLines> wanderCos {};
    std::array<double, kNumLines> wanderSin {};
    std::array<double, kNumLines> wanderCosInc {};
    std::array<double, kNumLines> wanderSinInc {};

    std::array<float, kNumLines> shelfB0Tgt {}, shelfB1Tgt {};
    std::array<float, kNumLines> shelfB0Cur {}, shelfB1Cur {};
    std::array<float, kNumLines> shelfX1 {}, shelfY1 {};
    std::array<float, kNumLines> lowB0Tgt {}, lowB1Tgt {};
    std::array<float, kNumLines> lowB0Cur {}, lowB1Cur {};
    std::array<float, kNumLines> lowX1 {}, lowY1 {};
    std::array<float, kNumLines> loopApX1 {}, loopApY1 {};

    std::vector<float> diffStorage;
    size_t diffStride = 512;
    size_t diffMask   = 511;
    std::array<size_t, 8> diffDelays {};
    std::array<size_t, 8> diffWriteIdx {};
};

} // namespace spaceweave
