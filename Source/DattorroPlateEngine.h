#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace spaceweave
{

// ============================================================================
// Jon Dattorro (1997) Figure-8 Plate Reverb Engine
// - Silky, dense plate character for percussion, keys, guitars, and solo vocals
//   (Cinematic Secrets Tips 12 & 28)
// - 4-stage input allpass diffuser chain + symmetric cross-coupled 2-tank loop
// - Double-precision quadrature LFO modulation on tank decay allpasses
// - Sample-rate-invariant RT60 + 6.5 kHz HF damping + 250 Hz LF damping
// - Multi-tap stereo output matrix, zero latency, strictly allocation-free
// ============================================================================
class DattorroPlateEngine
{
public:
    static constexpr double kPiPlate = 3.14159265358979323846;
    static constexpr double kTwoPi   = 6.28318530717958647692;
    static constexpr double kBaseSr  = 29761.0; // Dattorro paper reference rate

    void prepare(double newSampleRate)
    {
        sampleRate = std::isfinite(newSampleRate) ? std::max(8000.0, newSampleRate) : 48000.0;
        const double srScale = sampleRate / kBaseSr;

        auto scaleSamples = [&](int base) -> size_t
        {
            return static_cast<size_t>(std::max(4L, std::lround(static_cast<double>(base) * srScale)));
        };

        // 4 input diffuser delays (Dattorro Table 1)
        inDiffDelays = { scaleSamples(142), scaleSamples(107), scaleSamples(379), scaleSamples(277) };

        // Left & Right figure-8 tank delays: AP1 -> D1 -> Damping -> AP2 -> D2
        tankAp1Delay = { scaleSamples(672), scaleSamples(908) };
        tankD1Delay  = { scaleSamples(4453), scaleSamples(4217) };
        tankAp2Delay = { scaleSamples(1800), scaleSamples(2656) };
        tankD2Delay  = { scaleSamples(3720), scaleSamples(3163) };

        // Multi-tap stereo output positions scaled from Dattorro's paper
        tapL = { scaleSamples(266), scaleSamples(2974), scaleSamples(1913), scaleSamples(1996),
                 scaleSamples(1990), scaleSamples(187), scaleSamples(1066) };
        tapR = { scaleSamples(353), scaleSamples(3627), scaleSamples(1228), scaleSamples(2673),
                 scaleSamples(2111), scaleSamples(335), scaleSamples(121) };

        auto allocRing = [](Ring& r, size_t maxNeed)
        {
            size_t s = 64;
            while (s < maxNeed + 32)
                s <<= 1;
            r.buf.assign(s, 0.0f);
            r.mask = s - 1;
            r.w = 0;
        };

        for (size_t i = 0; i < 4; ++i)
            allocRing(inDiff[i], inDiffDelays[i]);

        for (size_t t = 0; t < 2; ++t)
        {
            allocRing(tankAp1[t], tankAp1Delay[t] + 32);
            allocRing(tankD1[t],  tankD1Delay[t] + 16);
            allocRing(tankAp2[t], tankAp2Delay[t] + 16);
            allocRing(tankD2[t],  tankD2Delay[t] + 16);
        }

        // Quadrature LFOs for tank AP1 modulation (0.71 Hz & 0.93 Hz)
        const double inc0 = kTwoPi * 0.71 / sampleRate;
        const double inc1 = kTwoPi * 0.93 / sampleRate;
        lfoCosInc = { std::cos(inc0), std::cos(inc1) };
        lfoSinInc = { std::sin(inc0), std::sin(inc1) };
        modExcursion = static_cast<float>(std::max(1.0, 12.0 * srScale));

        // Average half-loop delay in seconds for RT60 calibration
        const double avgHalfLoopSamples = 0.5 * (
            static_cast<double>(tankAp1Delay[0] + tankD1Delay[0] + tankAp2Delay[0] + tankD2Delay[0]) +
            static_cast<double>(tankAp1Delay[1] + tankD1Delay[1] + tankAp2Delay[1] + tankD2Delay[1])
        );
        halfLoopSec = std::max(0.01, avgHalfLoopSamples / sampleRate);

        // Precompute 1st-order HF LPF (6.5 kHz) and LF HPF (250 Hz) base constants
        hfCoeffBase = static_cast<float>(std::exp(-kTwoPi * 6500.0 / sampleRate));
        lfCoeff     = static_cast<float>(std::exp(-kTwoPi * 250.0 / sampleRate));

        setParameters(2.0f, 0.35f, 0.55f, 1.0f, 0.75f, 0.65f);
        reset();
    }

    void reset() noexcept
    {
        for (auto& r : inDiff)  r.clear();
        for (auto& r : tankAp1) r.clear();
        for (auto& r : tankD1)  r.clear();
        for (auto& r : tankAp2) r.clear();
        for (auto& r : tankD2)  r.clear();
        tankCross.fill(0.0f);
        hfState.fill(0.0f);
        lfState.fill(0.0f);
        lfoCos = { 1.0, 0.0 };
        lfoSin = { 0.0, 1.0 };
        ditherSign = 1.0f;
    }

    void setParameters(float rt60Seconds, float hfDamping, float modDepth = 0.55f,
                       float stereoWidth = 1.0f, float lfDecayMult = 0.75f, float diffusion = 0.65f,
                       bool freeze = false) noexcept
    {
        const float safeRt60  = std::isfinite(rt60Seconds) ? std::clamp(rt60Seconds, 0.25f, 8.0f) : 2.0f;
        const float safeDamp  = std::isfinite(hfDamping)   ? std::clamp(hfDamping,   0.0f, 0.95f) : 0.35f;
        const float safeMod   = std::isfinite(modDepth)    ? std::clamp(modDepth,    0.0f, 1.0f)  : 0.55f;
        const float safeWidth = std::isfinite(stereoWidth) ? std::clamp(stereoWidth, 0.0f, 1.0f)  : 1.0f;
        const float safeLf    = std::isfinite(lfDecayMult) ? std::clamp(lfDecayMult, 0.30f, 1.0f) : 0.75f;
        const float safeDiff  = std::isfinite(diffusion)   ? std::clamp(diffusion,   0.20f, 0.85f) : 0.65f;

        freezeActive   = freeze;
        decayGain      = freeze ? 0.9992f : static_cast<float>(std::min(0.996, std::pow(10.0, -3.0 * halfLoopSec / static_cast<double>(safeRt60))));
        // Sample-rate-invariant HF damping (maps hfDamping 0..0.95 -> 12 kHz .. 1.6 kHz)
        const double hfFc = freeze ? 16000.0 : (12000.0 * std::pow(1600.0 / 12000.0, static_cast<double>(safeDamp)));
        hfDampAmt      = static_cast<float>(std::clamp(std::exp(-kTwoPi * std::min(hfFc, sampleRate * 0.42) / sampleRate), 0.02, 0.96));
        lfCutAmt       = freeze ? 0.0f    : std::clamp((1.0f - safeLf) * 0.35f, 0.0f, 0.30f);
        modDepthTarget = safeMod;
        widthTarget    = safeWidth;
        inDiff1 = safeDiff;
        inDiff2 = safeDiff * 0.84f;
    }

    void processStereo(float* left, float* right, int numSamples) noexcept
    {
        if (left == nullptr || right == nullptr || numSamples <= 0 || tankD1[0].buf.empty())
            return;

        const float gDecay = decayGain;
        const float damp   = hfDampAmt;
        const float oneMinusDamp = 1.0f - damp;
        const float lfMix  = lfCutAmt;
        const float lfC    = lfCoeff;
        const float modD   = modDepthTarget;
        const float width  = widthTarget;
        const float d1g    = inDiff1;
        const float d2g    = inDiff2;
        constexpr float kTankAp1G = 0.70f;
        constexpr float kTankAp2G = 0.50f;

        for (int i = 0; i < numSamples; ++i)
        {
            ditherSign = -ditherSign;
            const float antiDenorm = ditherSign * 1.0e-18f;

            // 1. Mono-summed input with subtle EMT-140 tube/transformer warmth -> 4-stage Dattorro diffuser
            const float rawMono = freezeActive ? 0.0f : 0.5f * (left[i] + right[i]);
            float x = (std::tanh(rawMono * 1.18f) * (1.0f / 1.18f)) + antiDenorm;
            x = processAllpass(inDiff[0], inDiffDelays[0], x, d1g);
            x = processAllpass(inDiff[1], inDiffDelays[1], x, d1g);
            x = processAllpass(inDiff[2], inDiffDelays[2], x, d2g);
            x = processAllpass(inDiff[3], inDiffDelays[3], x, d2g);

            // 2. Figure-8 cross-coupled tanks (Left tank = 0, Right tank = 1)
            std::array<float, 2> nextCross {};
            for (size_t t = 0; t < 2; ++t)
            {
                const double c = lfoCos[t];
                const double s = lfoSin[t];
                const double cNext = c * lfoCosInc[t] - s * lfoSinInc[t];
                const double sNext = s * lfoCosInc[t] + c * lfoSinInc[t];
                lfoCos[t] = cNext;
                lfoSin[t] = sNext;

                const float tankIn = x + tankCross[1 - t] * gDecay;

                // Modulated tank allpass 1 (linear-interpolated read)
                const float modDelay = std::max(2.0f, static_cast<float>(tankAp1Delay[t]) + static_cast<float>(sNext) * modExcursion * modD);
                const float ap1Out = processModAllpass(tankAp1[t], modDelay, tankIn, -kTankAp1G);

                // Delay 1
                tankD1[t].write(ap1Out);
                const float d1Out = tankD1[t].read(tankD1Delay[t]);

                // HF damping LPF + gentle LF decay shelf inside feedback tank
                hfState[t] = oneMinusDamp * d1Out + damp * hfState[t];
                const float hfOut = hfState[t];

                lfState[t] = (1.0f - lfC) * hfOut + lfC * lfState[t];
                const float damped = hfOut - lfMix * lfState[t];

                // Tank allpass 2 + Delay 2
                const float ap2Out = processAllpass(tankAp2[t], tankAp2Delay[t], damped * gDecay, kTankAp2G);
                tankD2[t].write(ap2Out);
                nextCross[t] = tankD2[t].read(tankD2Delay[t]);
            }
            tankCross = nextCross;

            // 3. Dattorro 7-tap stereo output matrix
            float rawL =  0.60f * tankD1[1].read(tapL[0])
                        + 0.60f * tankD1[1].read(tapL[1])
                        - 0.60f * tankAp2[1].read(tapL[2])
                        + 0.60f * tankD2[1].read(tapL[3])
                        - 0.60f * tankD1[0].read(tapL[4])
                        - 0.60f * tankAp2[0].read(tapL[5])
                        - 0.60f * tankD2[0].read(tapL[6]);

            float rawR =  0.60f * tankD1[0].read(tapR[0])
                        + 0.60f * tankD1[0].read(tapR[1])
                        - 0.60f * tankAp2[0].read(tapR[2])
                        + 0.60f * tankD2[0].read(tapR[3])
                        - 0.60f * tankD1[1].read(tapR[4])
                        - 0.60f * tankAp2[1].read(tapR[5])
                        - 0.60f * tankD2[1].read(tapR[6]);

            rawL *= 0.42f;
            rawR *= 0.42f;

            const float mid  = 0.5f * (rawL + rawR);
            const float side = 0.5f * (rawL - rawR) * width;
            left[i]  = mid + side;
            right[i] = mid - side;
        }

        // Renormalize quadrature LFOs per block
        for (size_t t = 0; t < 2; ++t)
        {
            const double normSq = lfoCos[t] * lfoCos[t] + lfoSin[t] * lfoSin[t];
            if (std::isfinite(normSq) && normSq > 1e-12)
            {
                const double inv = 1.0 / std::sqrt(normSq);
                lfoCos[t] *= inv;
                lfoSin[t] *= inv;
            }
            else
            {
                lfoCos[t] = 1.0;
                lfoSin[t] = 0.0;
            }
        }
    }

    bool isFinite() const noexcept
    {
        for (size_t t = 0; t < 2; ++t)
        {
            if (!std::isfinite(tankCross[t]) || !std::isfinite(hfState[t]) || !std::isfinite(lfState[t])
             || !std::isfinite(lfoCos[t]) || !std::isfinite(lfoSin[t]))
                return false;
        }
        return true;
    }

private:
    struct Ring
    {
        std::vector<float> buf;
        size_t mask = 0;
        size_t w = 0;

        void clear() noexcept
        {
            std::fill(buf.begin(), buf.end(), 0.0f);
            w = 0;
        }

        inline void write(float v) noexcept
        {
            buf[w] = v;
            w = (w + 1) & mask;
        }

        inline float read(size_t delay) const noexcept
        {
            return buf[(w - delay) & mask];
        }

        inline float readLinear(float delay) const noexcept
        {
            const size_t d0 = static_cast<size_t>(std::floor(delay));
            const float frac = delay - static_cast<float>(d0);
            const float y0 = buf[(w - d0) & mask];
            const float y1 = buf[(w - d0 - 1) & mask];
            return y0 + frac * (y1 - y0);
        }
    };

    static inline float processAllpass(Ring& r, size_t delay, float x, float g) noexcept
    {
        const float d = r.read(delay);
        const float v = x - g * d;
        r.write(v);
        return d + g * v;
    }

    static inline float processModAllpass(Ring& r, float delay, float x, float g) noexcept
    {
        const float d = r.readLinear(delay);
        const float v = x - g * d;
        r.write(v);
        return d + g * v;
    }

    double sampleRate = 48000.0;
    double halfLoopSec = 0.25;
    float decayGain = 0.85f;
    float hfCoeffBase = 0.42f;
    float hfDampAmt = 0.28f;
    float lfCoeff = 0.968f;
    float lfCutAmt = 0.08f;
    float modExcursion = 16.0f;
    float modDepthTarget = 0.55f;
    float widthTarget = 1.0f;
    float inDiff1 = 0.65f;
    float inDiff2 = 0.55f;
    float ditherSign = 1.0f;
    bool freezeActive = false;

    std::array<Ring, 4> inDiff {};
    std::array<size_t, 4> inDiffDelays {};

    std::array<Ring, 2> tankAp1 {}, tankD1 {}, tankAp2 {}, tankD2 {};
    std::array<size_t, 2> tankAp1Delay {}, tankD1Delay {}, tankAp2Delay {}, tankD2Delay {};
    std::array<size_t, 7> tapL {}, tapR {};

    std::array<float, 2> tankCross {};
    std::array<float, 2> hfState {}, lfState {};
    std::array<double, 2> lfoCos { 1.0, 0.0 }, lfoSin { 0.0, 1.0 };
    std::array<double, 2> lfoCosInc { 1.0, 1.0 }, lfoSinInc { 0.0, 0.0 };
};

} // namespace spaceweave
