#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace spaceweave
{

// ============================================================================
// Parallel Tempo-Synced Stereo Ping-Pong Delay (Cinematic Secrets Tip 36)
// - Adds stereo width and spatial depth without extending reverb tail blur
// - Dotted-eighth (L) / Quarter-note (R) BPM-synced taps with 200 Hz HPF
//   and 5 kHz LPF inside the feedback loop
// - Zero allocations on audio thread, NaN-proof
// ============================================================================
class StereoDelayEngine
{
public:
    static constexpr double kTwoPi = 6.28318530717958647692;

    void prepare(double newSampleRate)
    {
        sampleRate = std::isfinite(newSampleRate) ? std::max(8000.0, newSampleRate) : 48000.0;
        // Support up to 2.0 seconds of delay at any sample rate
        const size_t need = static_cast<size_t>(std::ceil(sampleRate * 2.0)) + 64;
        size_t s = 256;
        while (s < need)
            s <<= 1;
        stride = s;
        mask   = s - 1;
        storage.assign(2 * stride, 0.0f);

        lpfCoeff = static_cast<float>(std::exp(-kTwoPi * 5000.0 / sampleRate));
        hpfCoeff = static_cast<float>(std::exp(-kTwoPi * 200.0 / sampleRate));
        smoothAlpha = static_cast<float>(1.0 - std::exp(-1.0 / (0.04 * sampleRate)));
        reset();
    }

    void reset() noexcept
    {
        std::fill(storage.begin(), storage.end(), 0.0f);
        writeIdx = 0;
        lpfState.fill(0.0f);
        hpfState.fill(0.0f);
        curDelayL = static_cast<float>(sampleRate * 0.375);
        curDelayR = static_cast<float>(sampleRate * 0.500);
    }

    void processStereoAdd(const float* inL, const float* inR,
                          float* outL, float* outR,
                          int numSamples, double bpm, float mixAmount, int syncDiv = 2) noexcept
    {
        if (inL == nullptr || inR == nullptr || outL == nullptr || outR == nullptr
            || numSamples <= 0 || storage.empty())
            return;

        const float safeMix = std::isfinite(mixAmount) ? std::clamp(mixAmount, 0.0f, 1.0f) : 0.0f;
        if (safeMix <= 1e-4f)
            return;

        const double safeBpm = (std::isfinite(bpm) && bpm > 20.0 && bpm < 300.0) ? bpm : 120.0;
        const double quarterSec = 60.0 / safeBpm;
        // 0 = 1/16, 1 = 1/8, 2 = 1/8D, 3 = 1/4, 4 = 1/4D
        static constexpr std::array<double, 5> kMultL { 0.25, 0.50, 0.75, 1.00, 1.50 };
        static constexpr std::array<double, 5> kMultR { 0.375, 0.75, 1.00, 1.50, 1.75 };
        const size_t divIdx = static_cast<size_t>(std::clamp(syncDiv, 0, 4));
        const float maxD = static_cast<float>(stride - 8);
        const float tgtL = std::clamp(static_cast<float>(quarterSec * kMultL[divIdx] * sampleRate), 16.0f, maxD);
        const float tgtR = std::clamp(static_cast<float>(quarterSec * kMultR[divIdx] * sampleRate), 16.0f, maxD);

        const float fb = 0.28f + 0.24f * safeMix; // 0.28..0.52 musical feedback
        const float gain = safeMix * 0.55f;
        const float lp = lpfCoeff;
        const float hp = hpfCoeff;
        const float sa = smoothAlpha;

        float* bufL = storage.data();
        float* bufR = storage.data() + stride;

        for (int i = 0; i < numSamples; ++i)
        {
            curDelayL += sa * (tgtL - curDelayL);
            curDelayR += sa * (tgtR - curDelayR);

            const float dL = readLinear(bufL, curDelayL);
            const float dR = readLinear(bufR, curDelayR);

            // Band-limit feedback (200 Hz HPF + 5 kHz LPF)
            lpfState[0] = (1.0f - lp) * dL + lp * lpfState[0];
            lpfState[1] = (1.0f - lp) * dR + lp * lpfState[1];
            hpfState[0] = (1.0f - hp) * lpfState[0] + hp * hpfState[0];
            hpfState[1] = (1.0f - hp) * lpfState[1] + hp * hpfState[1];

            const float fbL = lpfState[0] - hpfState[0];
            const float fbR = lpfState[1] - hpfState[1];

            // Cross-fed ping-pong write
            bufL[writeIdx] = inL[i] + fbR * fb;
            bufR[writeIdx] = inR[i] + fbL * fb;
            writeIdx = (writeIdx + 1) & mask;

            outL[i] += dL * gain;
            outR[i] += dR * gain;
        }
    }

    bool isFinite() const noexcept
    {
        return std::isfinite(lpfState[0]) && std::isfinite(lpfState[1])
            && std::isfinite(hpfState[0]) && std::isfinite(hpfState[1]);
    }

private:
    inline float readLinear(const float* buf, float delaySamples) const noexcept
    {
        const size_t d0 = static_cast<size_t>(std::floor(delaySamples));
        const float frac = delaySamples - static_cast<float>(d0);
        const float y0 = buf[(writeIdx - d0) & mask];
        const float y1 = buf[(writeIdx - d0 - 1) & mask];
        return y0 + frac * (y1 - y0);
    }

    double sampleRate = 48000.0;
    std::vector<float> storage;
    size_t stride = 0;
    size_t mask   = 0;
    size_t writeIdx = 0;
    float lpfCoeff = 0.5f;
    float hpfCoeff = 0.97f;
    float smoothAlpha = 0.001f;
    float curDelayL = 18000.0f;
    float curDelayR = 24000.0f;
    std::array<float, 2> lpfState {}, hpfState {};
};

// ============================================================================
// Wet-Only Octave-Up (+12 st) Shimmer Layer (Cinematic Secrets Tip 37)
// - Dual-grain Hann-windowed pitch shifter (+12 semitones) with gentle LPF
// - Zero latency, strictly allocation-free, layered onto wet reverb tail
// ============================================================================
class ShimmerEngine
{
public:
    static constexpr double kTwoPi = 6.28318530717958647692;

    void prepare(double newSampleRate)
    {
        sampleRate = std::isfinite(newSampleRate) ? std::max(8000.0, newSampleRate) : 48000.0;
        // ~45 ms grain window for smooth vocal/choir/pad octave-up shimmer
        grainSize = std::max(512.0f, static_cast<float>(std::lround(sampleRate * 0.045)));
        size_t s = 2048;
        while (s < static_cast<size_t>(grainSize * 2.5f))
            s <<= 1;
        stride = s;
        mask   = s - 1;
        storage.assign(2 * stride, 0.0f);

        lpfCoeff = static_cast<float>(std::exp(-kTwoPi * 7500.0 / sampleRate));
        reset();
    }

    void reset() noexcept
    {
        std::fill(storage.begin(), storage.end(), 0.0f);
        writeIdx = 0;
        phase = 0.0f;
        lpfState.fill(0.0f);
    }

    void processStereoAdd(float* wetL, float* wetR, int numSamples, float shimmerAmount) noexcept
    {
        if (wetL == nullptr || wetR == nullptr || numSamples <= 0 || storage.empty())
            return;

        const float amt = std::isfinite(shimmerAmount) ? std::clamp(shimmerAmount, 0.0f, 1.0f) : 0.0f;
        if (amt <= 1e-4f)
            return;

        const float gSize = grainSize;
        const float phaseInc = 1.0f / gSize; // +12 st = read pointer advances 2x (relative speed +1 sample/sample)
        const float lp = lpfCoeff;
        const float outGain = amt * 0.42f;
        const float fbGain  = amt * 0.22f;

        float* bufL = storage.data();
        float* bufR = storage.data() + stride;

        for (int i = 0; i < numSamples; ++i)
        {
            const float pA = phase;
            const float pB = (phase >= 0.5f) ? (phase - 0.5f) : (phase + 0.5f);

            // Delay sweeps from gSize down to 0 as phase goes 0..1 (+1 octave pitch shift)
            const float dA = (1.0f - pA) * gSize + 4.0f;
            const float dB = (1.0f - pB) * gSize + 4.0f;

            // Raised-cosine (Hann) crossfade windows (sum to 1.0)
            const float wA = 0.5f - 0.5f * std::cos(static_cast<float>(kTwoPi) * pA);
            const float wB = 1.0f - wA;

            const float shL = readLinear(bufL, dA) * wA + readLinear(bufL, dB) * wB;
            const float shR = readLinear(bufR, dA) * wA + readLinear(bufR, dB) * wB;

            lpfState[0] = (1.0f - lp) * shL + lp * lpfState[0];
            lpfState[1] = (1.0f - lp) * shR + lp * lpfState[1];

            // Write wet tail + gentle shimmer feedback (cross-channel for stereo bloom)
            bufL[writeIdx] = wetL[i] + lpfState[1] * fbGain;
            bufR[writeIdx] = wetR[i] + lpfState[0] * fbGain;
            writeIdx = (writeIdx + 1) & mask;

            phase += phaseInc;
            if (phase >= 1.0f)
                phase -= 1.0f;

            wetL[i] += lpfState[0] * outGain;
            wetR[i] += lpfState[1] * outGain;
        }
    }

    bool isFinite() const noexcept
    {
        return std::isfinite(lpfState[0]) && std::isfinite(lpfState[1]);
    }

private:
    inline float readLinear(const float* buf, float delaySamples) const noexcept
    {
        const size_t d0 = static_cast<size_t>(std::floor(delaySamples));
        const float frac = delaySamples - static_cast<float>(d0);
        const float y0 = buf[(writeIdx - d0) & mask];
        const float y1 = buf[(writeIdx - d0 - 1) & mask];
        return y0 + frac * (y1 - y0);
    }

    double sampleRate = 48000.0;
    float grainSize = 2160.0f;
    std::vector<float> storage;
    size_t stride = 0;
    size_t mask   = 0;
    size_t writeIdx = 0;
    float phase = 0.0f;
    float lpfCoeff = 0.37f;
    std::array<float, 2> lpfState {};
};

} // namespace spaceweave
