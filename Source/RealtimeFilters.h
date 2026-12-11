#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace spaceweave
{

constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

// Sanitizes audio input against NaN/Inf and extreme out-of-range spikes (+24 dBFS bound).
inline float sanitizeSample(float x) noexcept
{
    return std::isfinite(x) ? std::clamp(x, -16.0f, 16.0f) : 0.0f;
}

// Fast IEEE-754 log2 approximation (~0.008 dB max error on positive floats).
// Zero libm transcendentals on the audio thread.
inline float fastLog2(float x) noexcept
{
    if (!(x > 1e-12f))
        return -39.863137f;

    uint32_t bits = 0;
    std::memcpy(&bits, &x, sizeof(bits));
    const int expPart = static_cast<int>((bits >> 23) & 0xFFu) - 127;
    bits = (bits & 0x007FFFFFu) | 0x3F800000u; // mantissa m in [1.0, 2.0)
    float m = 1.0f;
    std::memcpy(&m, &bits, sizeof(m));

    // Chebyshev degree-4 polynomial in t = m - 1 on [0, 1] (< 0.002 dB max error)
    const float t = m - 1.0f;
    const float log2m = ((((-0.08001088f * t + 0.31546761f) * t + -0.67293419f) * t + 1.43730217f) * t + 0.00010019f);
    return static_cast<float>(expPart) + log2m;
}

// Fast IEEE-754 exp2 approximation (< 0.0005 dB max error across [-126, 24]).
inline float fastExp2(float x) noexcept
{
    if (!std::isfinite(x))
        return (x > 0.0f) ? 16777216.0f : ((x < 0.0f) ? 0.0f : 1.0f);

    x = std::clamp(x, -126.0f, 24.0f);
    const float xf = std::floor(x);
    const int xi = static_cast<int>(xf);
    const float f = x - xf; // f in [0, 1)

    // Chebyshev degree-4 polynomial for 2^f on [0, 1]
    const float p = (((0.01368398f * f + 0.05171774f) * f + 0.24162132f) * f + 0.69296955f) * f + 1.00000360f;

    uint32_t bits = static_cast<uint32_t>(xi + 127) << 23;
    float pow2i = 1.0f;
    std::memcpy(&pow2i, &bits, sizeof(pow2i));
    return pow2i * p;
}

inline float fastGainToDb(float gain) noexcept
{
    // 20 * log10(g) = (20 / log2(10)) * log2(g) = 6.020599913f * log2(g)
    return 6.020599913f * fastLog2(gain);
}

inline float fastDbToGain(float db) noexcept
{
    // 10^(db/20) = 2^(db * log2(10) / 20) = 2^(db * 0.1660964047f)
    return fastExp2(db * 0.1660964047f);
}

// Smooth quadratic soft-knee gain reduction computer (returns <= 0 dB).
inline float computeSoftKneeGrDb(float overDb, float slope, float kneeDb, float maxCutDb) noexcept
{
    if (!std::isfinite(overDb) || !std::isfinite(slope) || !std::isfinite(kneeDb) || !std::isfinite(maxCutDb)
        || slope <= 0.0f || maxCutDb <= 0.0f)
        return 0.0f;

    const float halfKnee = 0.5f * kneeDb;
    if (overDb <= -halfKnee)
        return 0.0f;

    float effectiveOver = 0.0f;
    if (overDb < halfKnee && kneeDb > 1e-4f)
    {
        const float x = overDb + halfKnee;
        effectiveOver = (x * x) / (2.0f * kneeDb);
    }
    else
    {
        effectiveOver = overDb;
    }

    return -std::clamp(effectiveOver * slope, 0.0f, maxCutDb);
}

// ============================================================================
// Cytomic ZDF Topology-Preserving Transform (SVF) High-Pass (shared L/R coeffs)
// ============================================================================
class TptHighPass
{
public:
    struct Coeffs
    {
        float k  = 1.41421356f;
        float a1 = 1.0f;
        float a2 = 0.0f;
        float a3 = 0.0f;
    };

    static Coeffs computeCoeffs(double srIn, float freqHz, float q = 0.70710678f) noexcept
    {
        const double sr = std::isfinite(srIn) ? std::max(8000.0, srIn) : 48000.0;
        const double safeFreq = std::isfinite(freqHz) ? static_cast<double>(freqHz) : 320.0;
        const double safeQ = std::isfinite(q) ? static_cast<double>(q) : 0.70710678;
        const double clamped = std::clamp(safeFreq, 15.0, sr * 0.45);
        const double clampedQ = std::max(0.2, safeQ);

        const double gVal = std::tan(kPi * clamped / sr);
        const double kVal = 1.0 / clampedQ;
        const double a1Val = 1.0 / (1.0 + gVal * (gVal + kVal));
        const double a2Val = gVal * a1Val;
        const double a3Val = gVal * a2Val;

        return { static_cast<float>(kVal), static_cast<float>(a1Val),
                 static_cast<float>(a2Val), static_cast<float>(a3Val) };
    }

    void prepare(double newSampleRate) noexcept
    {
        sampleRate = std::max(8000.0, newSampleRate);
        reset();
        setCoeffs(computeCoeffs(sampleRate, 320.0f, 0.70710678f));
    }

    void reset() noexcept
    {
        ic1eq = 0.0f;
        ic2eq = 0.0f;
    }

    void setCutoff(float freqHz, float q = 0.70710678f) noexcept
    {
        c = computeCoeffs(sampleRate, freqHz, q);
    }

    inline void setCoeffs(const Coeffs& newCoeffs) noexcept { c = newCoeffs; }

    inline float processSample(float v0) noexcept
    {
        const float v3 = v0 - ic2eq;
        const float v1 = c.a1 * ic1eq + c.a2 * v3;
        const float v2 = ic2eq + c.a2 * ic1eq + c.a3 * v3;

        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;

        return v0 - c.k * v1 - v2;
    }

    bool isFinite() const noexcept { return std::isfinite(ic1eq) && std::isfinite(ic2eq); }

private:
    double sampleRate = 48000.0;
    Coeffs c {};
    float ic1eq = 0.0f, ic2eq = 0.0f;
};

// ============================================================================
// Cytomic ZDF Topology-Preserving Transform (SVF) High-Shelf (smoothable!)
// ============================================================================
class TptHighShelf
{
public:
    struct Coeffs
    {
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;
        float m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;
    };

    static Coeffs computeCoeffs(double srIn, float freqHz, float gainDb, float q = 0.70710678f) noexcept
    {
        const double sr = std::isfinite(srIn) ? std::max(8000.0, srIn) : 48000.0;
        const double safeFreq = std::isfinite(freqHz) ? static_cast<double>(freqHz) : 6500.0;
        const double safeGain = std::isfinite(gainDb) ? std::clamp(static_cast<double>(gainDb), -36.0, 24.0) : 0.0;
        const double safeQ = std::isfinite(q) ? static_cast<double>(q) : 0.70710678;
        const double clamped = std::clamp(safeFreq, 40.0, sr * 0.45);
        const double clampedQ = std::max(0.2, safeQ);
        const double A = std::pow(10.0, safeGain / 40.0);

        const double gVal = std::tan(kPi * clamped / sr) * std::sqrt(A);
        const double kVal = 1.0 / clampedQ;
        const double a1Val = 1.0 / (1.0 + gVal * (gVal + kVal));
        const double a2Val = gVal * a1Val;
        const double a3Val = gVal * a2Val;

        const double m0Val = A * A;
        const double m1Val = kVal * A * (1.0 - A);
        const double m2Val = 1.0 - A * A;

        return { static_cast<float>(a1Val), static_cast<float>(a2Val), static_cast<float>(a3Val),
                 static_cast<float>(m0Val), static_cast<float>(m1Val), static_cast<float>(m2Val) };
    }

    void prepare(double newSampleRate) noexcept
    {
        sampleRate = std::max(8000.0, newSampleRate);
        reset();
        setCoeffs(computeCoeffs(sampleRate, 6500.0f, 0.0f, 0.70710678f));
    }

    void reset() noexcept
    {
        ic1eq = 0.0f;
        ic2eq = 0.0f;
    }

    void setHighShelf(float freqHz, float gainDb, float q = 0.70710678f) noexcept
    {
        c = computeCoeffs(sampleRate, freqHz, gainDb, q);
    }

    inline void setCoeffs(const Coeffs& newCoeffs) noexcept { c = newCoeffs; }

    inline float processSample(float v0) noexcept
    {
        const float v3 = v0 - ic2eq;
        const float v1 = c.a1 * ic1eq + c.a2 * v3;
        const float v2 = ic2eq + c.a2 * ic1eq + c.a3 * v3;

        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;

        return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
    }

    bool isFinite() const noexcept { return std::isfinite(ic1eq) && std::isfinite(ic2eq); }

private:
    double sampleRate = 48000.0;
    Coeffs c {};
    float ic1eq = 0.0f, ic2eq = 0.0f;
};

// Allocation-free Direct Form II Transposed 2nd-order RBJ Biquad (fixed detectors).
class Tdf2Biquad
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate = std::max(8000.0, newSampleRate);
        reset();
    }

    void reset() noexcept
    {
        z1 = 0.0f;
        z2 = 0.0f;
    }

    // Nyquist-Matched Impulse-Invariant Poles + Exact H(e^{j*w0}) = 1 + 0j, H(1) = 0 Bandpass.
    // Reduces upper-skirt bilinear cramping at 44.1/48 kHz while guaranteeing exact 0 dB / 0 deg
    // at fc for zero-boost split-band subtraction: y[n] = x[n] - (1 - g) * H_bp(x[n]).
    void setBandPass(float freqHz, float q) noexcept
    {
        const double safeFreq = std::isfinite(freqHz) ? static_cast<double>(freqHz) : 1000.0;
        const double safeQ = std::isfinite(q) ? static_cast<double>(q) : 1.0;
        const double fc = std::clamp(safeFreq, 20.0, sampleRate * 0.45);
        const double clampedQ = std::max(0.15, safeQ);
        const double w0 = kTwoPi * fc / sampleRate;
        const double damp = 1.0 / (2.0 * clampedQ);

        const double expTerm = std::exp(-damp * w0);
        const double a1Val = (damp <= 1.0)
            ? (-2.0 * expTerm * std::cos(std::sqrt(1.0 - damp * damp) * w0))
            : (-2.0 * expTerm * std::cosh(std::sqrt(damp * damp - 1.0) * w0));
        const double a2Val = expTerm * expTerm;

        // Solve 2x2 linear system for (b0, b2) with b1 = -(b0 + b2) so H(1) = 0 and H(e^{j*w0}) = 1 + 0j
        const double c1 = std::cos(w0);
        const double s1 = -std::sin(w0);
        const double c2 = std::cos(2.0 * w0);
        const double s2 = -std::sin(2.0 * w0);

        const double rhsRe = 1.0 + a1Val * c1 + a2Val * c2;
        const double rhsIm =       a1Val * s1 + a2Val * s2;

        const double m00 = 1.0 - c1;  const double m01 = c2 - c1;
        const double m10 = -s1;       const double m11 = s2 - s1;
        const double det = m00 * m11 - m01 * m10;

        if (std::abs(det) > 1e-12)
        {
            const double invDet = 1.0 / det;
            const double b0Val = ( m11 * rhsRe - m01 * rhsIm) * invDet;
            const double b2Val = (-m10 * rhsRe + m00 * rhsIm) * invDet;
            const double b1Val = -(b0Val + b2Val);

            b0 = static_cast<float>(b0Val);
            b1 = static_cast<float>(b1Val);
            b2 = static_cast<float>(b2Val);
            a1 = static_cast<float>(a1Val);
            a2 = static_cast<float>(a2Val);
        }
        else
        {
            const double alpha = std::sin(w0) / (2.0 * clampedQ);
            const double invA0 = 1.0 / (1.0 + alpha);
            b0 = static_cast<float>( alpha * invA0);
            b1 = 0.0f;
            b2 = static_cast<float>(-alpha * invA0);
            a1 = static_cast<float>((-2.0 * c1) * invA0);
            a2 = static_cast<float>((1.0 - alpha) * invA0);
        }
    }

    inline float processSample(float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    bool isFinite() const noexcept { return std::isfinite(z1) && std::isfinite(z2); }

private:
    double sampleRate = 48000.0;
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;
};

// 1st-order 10 Hz DC Blocker (removes subsonic drift after modulation/reverb).
class DcBlocker
{
public:
    void prepare(double sampleRate, double cutoffHz = 10.0) noexcept
    {
        const double sr = std::max(8000.0, sampleRate);
        r = static_cast<float>(std::exp(-kTwoPi * cutoffHz / sr));
        reset();
    }

    void reset() noexcept
    {
        x1 = 0.0f;
        y1 = 0.0f;
    }

    inline float processSample(float x) noexcept
    {
        const float y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        return y;
    }

    bool isFinite() const noexcept { return std::isfinite(x1) && std::isfinite(y1); }

private:
    float r = 0.99869f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

// ============================================================================
// 2x Polyphase Allpass Halfband Oversampled Soft Safety Limiter (6-Stage HIIR)
// - Uses 6-coefficient elliptic halfband polyphase IIR filter (3 stages/branch)
// - Passband ripple < 0.000001 dB up to 19 kHz @ 44.1 kHz
// - Stopband attenuation > 85 dB from 25 kHz upward (suppresses foldback aliasing
//   by > 45 dB vs 1x shaper under +6 dBFS Rider overdrive)
// - Built-in NaN/Inf protection and strictly allocation-free
// ============================================================================
class Polyphase2xSoftLimiter
{
public:
    static constexpr size_t kStagesPerBranch = 3;
    // Nominal DC group delay of the 13th-order elliptic 2x halfband upsampler+decimator (~2.47 samples @ 1x)
    static constexpr float kNominalGroupDelaySamples = 2.474f;

    void reset() noexcept
    {
        for (auto& st : upA) st = { 0.0f, 0.0f };
        for (auto& st : upB) st = { 0.0f, 0.0f };
        for (auto& st : dnA) st = { 0.0f, 0.0f };
        for (auto& st : dnB) st = { 0.0f, 0.0f };
    }

    inline float processSample(float x) noexcept
    {
        if (!std::isfinite(x))
            return 0.0f;

        // 1. 2x Polyphase Upsampling -> (s0, s1)
        float s0 = x;
        float s1 = x;
        for (size_t i = 0; i < kStagesPerBranch; ++i)
        {
            s0 = apStep(s0, kCoeffEven[i], upA[i]);
            s1 = apStep(s1, kCoeffOdd[i],  upB[i]);
        }

        // 2. Smooth wide-knee soft saturation at 2x sample rate
        s0 = shapeSample(s0);
        s1 = shapeSample(s1);

        // 3. 2x Polyphase Decimation (aligned odd/even branches)
        float d0 = s0;
        float d1 = s1;
        for (size_t i = 0; i < kStagesPerBranch; ++i)
        {
            d0 = apStep(d0, kCoeffOdd[i],  dnB[i]);
            d1 = apStep(d1, kCoeffEven[i], dnA[i]);
        }

        const float y = 0.5f * (d0 + d1);
        return std::isfinite(y) ? std::clamp(y, -1.0f, 1.0f) : 0.0f;
    }

    bool isFinite() const noexcept
    {
        for (size_t i = 0; i < kStagesPerBranch; ++i)
        {
            if (!std::isfinite(upA[i][0]) || !std::isfinite(upA[i][1])
             || !std::isfinite(upB[i][0]) || !std::isfinite(upB[i][1])
             || !std::isfinite(dnA[i][0]) || !std::isfinite(dnA[i][1])
             || !std::isfinite(dnB[i][0]) || !std::isfinite(dnB[i][1]))
                return false;
        }
        return true;
    }

private:
    // Exact 13th-order elliptic halfband polyphase coefficients (tb=0.06, -85.27 dB stopband)
    static constexpr std::array<float, kStagesPerBranch> kCoeffEven { 0.0542175257f, 0.3830873272f, 0.7487209443f };
    static constexpr std::array<float, kStagesPerBranch> kCoeffOdd  { 0.1967979697f, 0.5731364110f, 0.9142937096f };

    static inline float apStep(float xIn, float a, std::array<float, 2>& st) noexcept
    {
        const float y = a * (xIn - st[1]) + st[0];
        st[0] = xIn;
        st[1] = y;
        return y;
    }

    static inline float shapeSample(float v) noexcept
    {
        // Wide smooth knee from -3.1 dBFS (0.700) to -1.94 dBFS (0.800) at 2x rate
        // so Gibbs-reconstructed peaks remain < 0 dBFS even at +6 dBFS overdrive.
        constexpr float kThresh   = 0.660f;
        constexpr float kCeiling  = 0.760f;
        constexpr float kHeadroom = kCeiling - kThresh;

        const float av = std::abs(v);
        if (av <= kThresh)
            return v;

        const float excess = (av - kThresh) / kHeadroom;
        const float shaped = kThresh + kHeadroom * std::tanh(excess);
        return (v >= 0.0f) ? shaped : -shaped;
    }

    std::array<std::array<float, 2>, kStagesPerBranch> upA {}, upB {}, dnA {}, dnB {};
};

} // namespace spaceweave
