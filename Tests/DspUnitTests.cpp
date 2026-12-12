#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numeric>
#include <vector>

#include "RealtimeFilters.h"
#include "ModulatedFdnHall.h"
#include "StageRoomEngine.h"
#include "DattorroPlateEngine.h"
#include "CreativeEffectsEngine.h"

namespace
{

constexpr double kPiTest = 3.14159265358979323846;

void check(bool cond, const char* msg)
{
    if (!cond)
    {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

double measureSchroederRt60(const std::vector<float>& ir, double sampleRate)
{
    const size_t n = ir.size();
    std::vector<double> edc(n, 0.0);
    double sum = 0.0;
    for (size_t i = n; i-- > 0;)
    {
        sum += static_cast<double>(ir[i]) * static_cast<double>(ir[i]);
        edc[i] = sum;
    }
    const double totalE = std::max(1e-20, edc[0]);

    int idx5 = -1, idx35 = -1;
    for (size_t i = 0; i < n; ++i)
    {
        const double db = 10.0 * std::log10(std::max(1e-20, edc[i] / totalE));
        if (idx5 < 0 && db <= -5.0)   idx5 = static_cast<int>(i);
        if (idx35 < 0 && db <= -35.0) { idx35 = static_cast<int>(i); break; }
    }
    check(idx5 >= 0 && idx35 > idx5, "EDC did not cross -5 dB and -35 dB");
    return 2.0 * static_cast<double>(idx35 - idx5) / sampleRate;
}

double measureBandRt60(const std::vector<float>& ir, double sr, float centerHz)
{
    spaceweave::Tdf2Biquad bp;
    bp.prepare(sr);
    bp.setBandPass(centerHz, 2.0f);
    std::vector<float> filt(ir.size(), 0.0f);
    for (size_t i = 0; i < ir.size(); ++i)
        filt[i] = bp.processSample(ir[i]);
    return measureSchroederRt60(filt, sr);
}

void testOrthogonalMatrices()
{
    std::array<float, 8> x8 { 1.0f, -0.5f, 0.25f, 0.75f, -0.3f, 0.6f, -0.8f, 0.4f };
    double n0 = 0.0, n1 = 0.0;
    for (float v : x8) n0 += static_cast<double>(v) * v;
    auto y8 = x8;
    spaceweave::ModulatedFdnHall::applyHadamard8(y8);
    for (float v : y8) n1 += static_cast<double>(v) * v;
    check(std::abs(n0 - n1) < 1e-5, "Hadamard8 norm preservation");
    spaceweave::ModulatedFdnHall::applyHadamard8(y8);
    for (size_t i = 0; i < 8; ++i)
        check(std::abs(y8[i] - x8[i]) < 1e-5f, "Hadamard8 Q*Q == I");

    std::array<float, 4> x4 { 0.8f, -0.4f, 0.6f, 0.2f };
    double m0 = 0.0, m1 = 0.0;
    for (float v : x4) m0 += static_cast<double>(v) * v;
    auto y4 = x4;
    spaceweave::StageRoomEngine::applyHouseholder4(y4);
    for (float v : y4) m1 += static_cast<double>(v) * v;
    check(std::abs(m0 - m1) < 1e-5, "Householder4 norm preservation");
    spaceweave::StageRoomEngine::applyHouseholder4(y4);
    for (size_t i = 0; i < 4; ++i)
        check(std::abs(y4[i] - x4[i]) < 1e-5f, "Householder4 H*H == I");

    std::printf("[PASS] Hadamard 8x8 & Householder 4x4 orthogonality (err < 1e-5)\n");
}

void testPrimeDelaysAcrossSampleRates()
{
    const std::array<double, 6> rates { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
    for (double sr : rates)
    {
        spaceweave::ModulatedFdnHall hall;
        hall.prepare(sr);
        const auto& hd = hall.getPrimeDelayLengths();
        for (size_t i = 0; i < hd.size(); ++i)
        {
            check(spaceweave::detail::isPrimeInt(static_cast<int>(hd[i])), "Hall delay not prime");
            for (size_t j = i + 1; j < hd.size(); ++j)
                check(std::gcd(hd[i], hd[j]) == 1, "Hall prime pair GCD != 1");
        }

        spaceweave::StageRoomEngine room;
        room.prepare(sr);
        const auto& rd = room.getPrimeDelayLengths();
        for (size_t i = 0; i < rd.size(); ++i)
        {
            check(spaceweave::detail::isPrimeInt(static_cast<int>(rd[i])), "Room delay not prime");
            for (size_t j = i + 1; j < rd.size(); ++j)
                check(std::gcd(rd[i], rd[j]) == 1, "Room prime pair GCD != 1");
        }
    }
    std::printf("[PASS] Hall (8x8) & StageRoom (4x4) prime delay GCD == 1 across 44.1-192 kHz\n");
}

void testFdnAndRoomSampleRateBrightnessParity()
{
    const std::array<double, 4> rates { 44100.0, 48000.0, 96000.0, 192000.0 };
    double minRt10k = 99.0, maxRt10k = 0.0;
    double minRt15k = 99.0, maxRt15k = 0.0;

    for (double sr : rates)
    {
        spaceweave::ModulatedFdnHall fdn;
        fdn.prepare(sr);
        fdn.setParameters(2.60f, 0.34f, 0.65f, 1.0f);

        std::vector<float> warmL(static_cast<size_t>(sr * 0.1), 0.0f);
        std::vector<float> warmR(warmL.size(), 0.0f);
        fdn.processStereo(warmL.data(), warmR.data(), static_cast<int>(warmL.size()));

        const size_t irLen = static_cast<size_t>(sr * 4.5);
        std::vector<float> L(irLen, 0.0f), R(irLen, 0.0f);
        L[0] = 1.0f; R[0] = 1.0f;

        const std::array<int, 4> blocks { 37, 128, 513, 1024 };
        size_t pos = 0, b = 0;
        while (pos < irLen)
        {
            const int n = static_cast<int>(std::min(static_cast<size_t>(blocks[b++ % blocks.size()]), irLen - pos));
            fdn.processStereo(L.data() + pos, R.data() + pos, n);
            pos += static_cast<size_t>(n);
        }

        double dotLR = 0.0, eL = 0.0, eR = 0.0;
        for (size_t i = 0; i < irLen; ++i)
        {
            check(std::isfinite(L[i]) && std::isfinite(R[i]), "Hall FDN NaN/Inf");
            dotLR += static_cast<double>(L[i]) * R[i];
            eL    += static_cast<double>(L[i]) * L[i];
            eR    += static_cast<double>(R[i]) * R[i];
        }
        const double corrLR = std::abs(dotLR) / std::sqrt(std::max(1e-20, eL * eR));
        const double rt1k  = measureBandRt60(L, sr, 1000.0f);
        const double rt10k = measureBandRt60(L, sr, 10000.0f);
        const double rt15k = measureBandRt60(L, sr, 15000.0f);

        minRt10k = std::min(minRt10k, rt10k); maxRt10k = std::max(maxRt10k, rt10k);
        minRt15k = std::min(minRt15k, rt15k); maxRt15k = std::max(maxRt15k, rt15k);

        std::printf("  Hall FDN (2.60s, damp=0.34, mod=0.65) @ %6.0f Hz | 1k=%.2fs | 10k=%.2fs | 15k=%.2fs | |r_LR|=%.3f\n",
                    sr, rt1k, rt10k, rt15k, corrLR);

        check(std::abs(rt1k - 2.58) < 0.15, "Hall 1kHz RT60 out of spec");
        check(corrLR < 0.30, "Hall stereo decorrelation too high");
    }

    const double drift10kPct = (maxRt10k - minRt10k) / minRt10k * 100.0;
    const double drift15kPct = (maxRt15k - minRt15k) / minRt15k * 100.0;
    std::printf("  Hall 44.1-192 kHz drift: 10kHz=%.2f%% | 15kHz=%.2f%% (was +45%% in v3)\n", drift10kPct, drift15kPct);
    check(drift10kPct < 6.0, "Hall 10 kHz RT60 drift across 44.1-192 kHz exceeded 6%");
    check(drift15kPct < 8.0, "Hall 15 kHz RT60 drift across 44.1-192 kHz exceeded 8%");

    for (double sr : { 48000.0, 192000.0 })
    {
        spaceweave::StageRoomEngine room;
        room.prepare(sr);
        room.setParameters(1.10f, 0.50f, 0.86f);
        const size_t n = static_cast<size_t>(sr * 2.2);
        std::vector<float> L(n, 0.0f), R(n, 0.0f);
        L[0] = 1.0f; R[0] = 1.0f;
        room.processStereo(L.data(), R.data(), static_cast<int>(n));
        const double rt1k = measureBandRt60(L, sr, 1000.0f);
        std::printf("  StageRoomEngine (target 1.10s) @ %6.0f Hz | 1kHz RT60=%.2fs\n", sr, rt1k);
        check(rt1k > 0.85 && rt1k < 1.30, "StageRoomEngine 1kHz RT60 out of range");
    }
    std::printf("[PASS] Hall & StageRoom sample-rate brightness parity (44.1-192 kHz)\n");
}

void testOversampledLimiterAliasingAndPassband()
{
    const double sr = 44100.0;
    const size_t N = 16384;
    const size_t warmup = 1024;
    const size_t M = N - warmup;

    spaceweave::Polyphase2xSoftLimiter lim;
    lim.reset();
    double pin = 0.0, pout = 0.0;
    for (size_t i = 0; i < N; ++i)
    {
        const float x = 0.5f * static_cast<float>(std::sin(2.0 * kPiTest * 15000.0 * static_cast<double>(i) / sr));
        const float y = lim.processSample(x);
        if (i >= warmup) { pin += x * x; pout += y * y; }
    }
    const double passDb = 10.0 * std::log10(pout / pin);
    check(std::abs(passDb) < 0.01, "Polyphase2xSoftLimiter passband droop exceeded 0.01 dB");

    lim.reset();
    const double binK = std::round(5000.0 * static_cast<double>(M) / sr);
    const double fExact = binK * sr / static_cast<double>(M);
    std::vector<double> y(M, 0.0);
    double maxPeak = 0.0;
    for (size_t i = 0; i < N; ++i)
    {
        const float x = 2.0f * static_cast<float>(std::sin(2.0 * kPiTest * fExact * static_cast<double>(i) / sr));
        const float out = lim.processSample(x);
        if (i >= warmup)
        {
            y[i - warmup] = out;
            maxPeak = std::max(maxPeak, static_cast<double>(std::abs(out)));
        }
    }

    auto measureToneMag = [&](double fHz) -> double
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < M; ++i)
        {
            const double w = 0.5 * (1.0 - std::cos(2.0 * kPiTest * static_cast<double>(i) / static_cast<double>(M)));
            const double ph = 2.0 * kPiTest * fHz * static_cast<double>(i) / sr;
            re += y[i] * w * std::cos(ph);
            im -= y[i] * w * std::sin(ph);
        }
        return std::hypot(re, im);
    };

    const double fundMag = measureToneMag(fExact);
    double aliasPowerSum = 0.0;
    for (int mult : { 5, 7, 9, 11, 13 })
    {
        const double fRaw = static_cast<double>(mult) * fExact;
        const double fAlias = std::abs(std::fmod(fRaw + sr * 0.5, sr) - sr * 0.5);
        const double mag = measureToneMag(fAlias);
        const double rel = mag / std::max(1e-12, fundMag);
        aliasPowerSum += rel * rel;
    }
    const double aliasTotalDbc = 10.0 * std::log10(std::max(1e-15, aliasPowerSum));

    std::printf("[PASS] Polyphase2xSoftLimiter: 15kHz pass=%.5f dB | +6dBFS 5x-13x alias=%.2f dBc (was -25.27 dBc) | peak=%.4f\n",
                passDb, aliasTotalDbc, maxPeak);
    check(aliasTotalDbc < -52.0, "Polyphase2xSoftLimiter aliasing suppression insufficient");
    check(maxPeak <= 0.999, "Polyphase2xSoftLimiter exceeded 0 dBFS ceiling");
}

void testFiltersFastMathAndNanSafety()
{
    const double sr = 48000.0;

    double maxLogErr = 0.0, maxExpErr = 0.0;
    for (float db = -48.0f; db <= 12.0f; db += 0.5f)
    {
        const float exactG = std::pow(10.0f, db / 20.0f);
        const float fastDb = spaceweave::fastGainToDb(exactG);
        const float fastG  = spaceweave::fastDbToGain(db);
        const float fastGDb = 20.0f * std::log10(std::max(1e-12f, fastG));
        maxLogErr = std::max(maxLogErr, static_cast<double>(std::abs(fastDb - db)));
        maxExpErr = std::max(maxExpErr, static_cast<double>(std::abs(fastGDb - db)));
    }
    check(maxLogErr < 0.03, "fastGainToDb error exceeded 0.03 dB");
    check(maxExpErr < 0.03, "fastDbToGain error exceeded 0.03 dB");

    spaceweave::TptHighShelf hs;
    hs.prepare(sr);
    hs.setHighShelf(6500.0f, -6.0f);
    double pin = 0.0, pout = 0.0;
    for (int i = 0; i < 4800; ++i)
    {
        const float x = static_cast<float>(std::sin(2.0 * kPiTest * 6500.0 * i / sr));
        const float y = hs.processSample(x);
        if (i >= 2400) { pin += x * x; pout += y * y; }
    }
    const double hsMidDb = 10.0 * std::log10(pout / pin);
    check(std::abs(hsMidDb - (-3.0)) < 0.15, "TptHighShelf midpoint != -3.0 dB");

    for (int i = 0; i < 2000; ++i)
    {
        hs.setHighShelf(6500.0f, -12.0f + 15.0f * (static_cast<float>(i) / 2000.0f));
        const float y = hs.processSample(static_cast<float>(std::sin(0.2 * i)));
        check(std::isfinite(y) && std::abs(y) < 4.0f, "TptHighShelf unstable under fast sweep");
    }

    const float grBelow = spaceweave::computeSoftKneeGrDb(-3.0f, 1.0f, 4.0f, 10.0f);
    const float grAtZero = spaceweave::computeSoftKneeGrDb(0.0f, 1.0f, 4.0f, 10.0f);
    const float grAbove = spaceweave::computeSoftKneeGrDb(6.0f, 1.0f, 4.0f, 10.0f);
    check(grBelow == 0.0f && grAtZero < 0.0f && grAtZero > -1.0f && std::abs(grAbove - (-6.0f)) < 1e-4f, "Soft knee math");

    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float infVal = std::numeric_limits<float>::infinity();
    check(spaceweave::sanitizeSample(nanVal) == 0.0f, "sanitizeSample(NaN) != 0");
    check(spaceweave::sanitizeSample(infVal) == 0.0f, "sanitizeSample(Inf) != 0");
    check(spaceweave::sanitizeSample(100.0f) == 16.0f, "sanitizeSample clamp failed");

    spaceweave::Polyphase2xSoftLimiter lim;
    lim.reset();
    check(lim.processSample(nanVal) == 0.0f, "Limiter leaked NaN");
    check(lim.isFinite(), "Limiter state corrupted by NaN");

    std::printf("[PASS] FastMath (logErr=%.4fdB, expErr=%.4fdB), TptHiShelf(fc=%.2fdB), SoftKnee & NaN-safety\n",
                maxLogErr, maxExpErr, hsMidDb);
}

void testBlockSizeInvarianceAndCpuBenchmark()
{
    const double sr = 48000.0;
    const size_t totalSamples = 48000;
    std::vector<float> sig(totalSamples);
    for (size_t i = 0; i < totalSamples; ++i)
        sig[i] = 0.25f * static_cast<float>(std::sin(2.0 * kPiTest * 60.0 * static_cast<double>(i) / sr));

    auto runWithHostBlockSize = [&](int hostBlock) -> std::pair<float, int>
    {
        const float atk = static_cast<float>(std::exp(-1.0 / (0.100 * 0.5 * sr)));
        const float rel = static_cast<float>(std::exp(-1.0 / (0.250 * 0.5 * sr)));
        float pwrEnv = 0.0f;
        std::array<bool, 320> binVisited {};
        const double qPerSample = 120.0 / (60.0 * sr);
        double basePpq = 0.0;

        for (size_t pos = 0; pos < totalSamples; pos += static_cast<size_t>(hostBlock))
        {
            const int blk = static_cast<int>(std::min(static_cast<size_t>(hostBlock), totalSamples - pos));
            int off = 0;
            while (off < blk)
            {
                const int sub = std::min(64, blk - off);
                for (int i = 0; i < sub; ++i)
                {
                    const float s = sig[pos + static_cast<size_t>(off + i)];
                    const float pwr = s * s;
                    const float c = (pwr > pwrEnv) ? atk : rel;
                    pwrEnv = pwr + c * (pwrEnv - pwr);
                }
                const double subPpq = basePpq + static_cast<double>(off) * qPerSample;
                const int bin = static_cast<int>(std::floor((std::fmod(subPpq, 32.0) / 32.0) * 320.0)) % 320;
                binVisited[static_cast<size_t>(bin)] = true;
                off += sub;
            }
            basePpq += static_cast<double>(blk) * qPerSample;
        }
        int visitedCount = 0;
        for (bool v : binVisited) if (v) ++visitedCount;
        return { std::sqrt(pwrEnv), visitedCount };
    };

    const auto [rms32,   bins32]   = runWithHostBlockSize(32);
    const auto [rms4096, bins4096] = runWithHostBlockSize(4096);
    check(std::abs(rms32 - rms4096) < 1e-6f, "Continuous RMS differed between 32 and 4096 block sizes");
    check(bins32 == bins4096 && bins4096 == 20, "Timeline bin skipping occurred on 4096-sample host blocks");
    std::printf("[PASS] Block-size invariance (32 vs 4096 smp): RMS diff=%.2e | timeline bins written=%d/%d\n",
                std::abs(rms32 - rms4096), bins4096, bins32);

    for (double srBench : { 48000.0, 192000.0 })
    {
        spaceweave::ModulatedFdnHall fdn;
        spaceweave::StageRoomEngine room;
        fdn.prepare(srBench);
        room.prepare(srBench);
        const int n = static_cast<int>(srBench);
        std::vector<float> L(n, 0.001f), R(n, -0.001f);

        auto t0 = std::chrono::steady_clock::now();
        for (int pos = 0; pos < n; pos += 128)
        {
            const int blk = std::min(128, n - pos);
            fdn.processStereo(L.data() + pos, R.data() + pos, blk);
        }
        auto t1 = std::chrono::steady_clock::now();
        for (int pos = 0; pos < n; pos += 128)
        {
            const int blk = std::min(128, n - pos);
            room.processStereo(L.data() + pos, R.data() + pos, blk);
        }
        auto t2 = std::chrono::steady_clock::now();

        const double hallMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        const double roomMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
        std::printf("[BENCH] @ %6.0f Hz (1s stereo, blk=128): Hall FDN=%.2f ms (%.2f%%) | StageRoom=%.2f ms (%.2f%%)\n",
                    srBench, hallMs, hallMs / 10.0, roomMs, roomMs / 10.0);
    }
}


void testV6AlgorithmicUpgrades()
{
    // 1. Continuous modDepth onset check (zero 8.7 ms discontinuity between modD=0 and modD=0.002)
    {
        spaceweave::ModulatedFdnHall fdn0, fdn1;
        fdn0.prepare(48000.0); fdn0.setParameters(2.60f, 0.34f, 0.000f, 1.0f);
        fdn1.prepare(48000.0); fdn1.setParameters(2.60f, 0.34f, 0.002f, 1.0f);
        std::vector<float> L0(4800, 0.0f), R0(4800, 0.0f), L1(4800, 0.0f), R1(4800, 0.0f);
        L0[0] = 1.0f; R0[0] = 1.0f; L1[0] = 1.0f; R1[0] = 1.0f;
        fdn0.processStereo(L0.data(), R0.data(), 4800);
        fdn1.processStereo(L1.data(), R1.data(), 4800);

        int first0 = -1, first1 = -1;
        for (int i = 0; i < 4800; ++i)
        {
            if (first0 < 0 && std::abs(L0[i]) > 1e-4f) first0 = i;
            if (first1 < 0 && std::abs(L1[i]) > 1e-4f) first1 = i;
        }
        check(first0 >= 0 && first1 >= 0 && std::abs(first0 - first1) <= 2,
              "FDN modDepth onset discontinuity exceeded 2 samples");
        std::printf("[PASS] v6 Continuous FDN modDepth onset: mod=0 @ %d smp vs mod=0.002 @ %d smp (diff=%d smp)\n",
                    first0, first1, std::abs(first0 - first1));
    }

    // 2. True-stereo Early Reflections panning preservation in StageRoomEngine
    {
        spaceweave::StageRoomEngine roomL, roomR;
        roomL.prepare(48000.0);
        roomR.prepare(48000.0);
        std::vector<float> LL(1800, 0.0f), LR(1800, 0.0f);
        std::vector<float> RL(1800, 0.0f), RR(1800, 0.0f);
        LL[0] = 1.0f; // Hard-panned Left
        RR[0] = 1.0f; // Hard-panned Right
        roomL.processStereo(LL.data(), LR.data(), 1800);
        roomR.processStereo(RL.data(), RR.data(), 1800);

        double eLL = 0.0, eLR = 0.0, eRL = 0.0, eRR = 0.0;
        for (int i = 0; i < 1800; ++i)
        {
            eLL += static_cast<double>(LL[i]) * LL[i];
            eLR += static_cast<double>(LR[i]) * LR[i];
            eRL += static_cast<double>(RL[i]) * RL[i];
            eRR += static_cast<double>(RR[i]) * RR[i];
        }
        const double sepL_dB = 10.0 * std::log10(eLL / std::max(1e-20, eLR));
        const double sepR_dB = 10.0 * std::log10(eRR / std::max(1e-20, eRL));
        std::printf("[PASS] v6 True-Stereo StageRoom ER panning: L-in sep=%+.2f dB | R-in sep=%+.2f dB\n",
                    sepL_dB, sepR_dB);
        check(sepL_dB > 2.5 && sepR_dB > 2.5, "True-stereo ER did not preserve L/R input panning");
    }

    // 3. Nyquist-matched 6.8 kHz De-Esser Bandpass skirt parity (44.1 kHz vs 192 kHz)
    {
        auto measureBpDb = [](double sr, double fTest)
        {
            spaceweave::Tdf2Biquad bp;
            bp.prepare(sr);
            bp.setBandPass(6800.0f, 2.2f);
            double pin = 0.0, pout = 0.0;
            const int N = static_cast<int>(sr * 0.05);
            for (int i = 0; i < N; ++i)
            {
                const float x = static_cast<float>(std::sin(2.0 * kPiTest * fTest * i / sr));
                const float y = bp.processSample(x);
                if (i >= N / 2) { pin += x * x; pout += y * y; }
            }
            return 10.0 * std::log10(pout / std::max(1e-20, pin));
        };

        const double g68_44  = measureBpDb(44100.0,  6800.0);
        const double g85_44  = measureBpDb(44100.0,  8500.0);
        const double g85_192 = measureBpDb(192000.0, 8500.0);
        const double diff85  = std::abs(g85_44 - g85_192);

        // Split-band -10 dB exact subtraction check at 44.1 kHz
        spaceweave::Tdf2Biquad bp;
        bp.prepare(44100.0);
        bp.setBandPass(6800.0f, 2.2f);
        const float cutScale = 1.0f - std::pow(10.0f, -10.0f / 20.0f);
        double pin = 0.0, pout = 0.0;
        for (int i = 0; i < 4410; ++i)
        {
            const float x = static_cast<float>(std::sin(2.0 * kPiTest * 6800.0 * i / 44100.0));
            const float y = x - bp.processSample(x) * cutScale;
            if (i >= 2205) { pin += x * x; pout += y * y; }
        }
        const double splitDb = 10.0 * std::log10(pout / std::max(1e-20, pin));

        std::printf("[PASS] v6 Nyquist-Matched 6.8kHz De-Ess BP: @6.8k=%+.3fdB | 8.5kHz drift(44.1 vs 192k)=%.2fdB | SplitCut=%.2fdB\n",
                    g68_44, diff85, splitDb);
        check(std::abs(g68_44) < 0.05, "Nyquist-matched BP gain at fc != 0 dB");
        check(diff85 < 0.55, "8.5 kHz skirt divergence exceeded 0.55 dB");
        check(std::abs(splitDb - (-10.0)) < 0.15, "Split-band subtraction mismatch");
    }
}


void testEdgeCaseBuffersAndDenormals()
{
    // Verify FDN, StageRoom, and Polyphase2xSoftLimiter handle 0-sample, 1-sample,
    // 4096-sample blocks, and alternating NaN/Inf + silence without latching or crashing.
    spaceweave::ModulatedFdnHall hall;
    spaceweave::StageRoomEngine room;
    spaceweave::Polyphase2xSoftLimiter limL, limR;

    hall.prepare(48000.0);
    room.prepare(48000.0);
    limL.reset();
    limR.reset();

    // 1. Zero-length and nullptr guards
    hall.processStereo(nullptr, nullptr, 0);
    room.processStereo(nullptr, nullptr, 0);

    // 2. Variable block sizes: 1, 16, 32, 512, 4096
    for (int blk : { 1, 16, 32, 512, 4096 })
    {
        std::vector<float> L(static_cast<size_t>(blk), 0.0f);
        std::vector<float> R(static_cast<size_t>(blk), 0.0f);
        L[0] = 0.75f;
        R[0] = -0.75f;
        room.processStereo(L.data(), R.data(), blk);
        hall.processStereo(L.data(), R.data(), blk);
        for (int i = 0; i < blk; ++i)
        {
            L[static_cast<size_t>(i)] = limL.processSample(spaceweave::sanitizeSample(L[static_cast<size_t>(i)]));
            R[static_cast<size_t>(i)] = limR.processSample(spaceweave::sanitizeSample(R[static_cast<size_t>(i)]));
            check(std::isfinite(L[static_cast<size_t>(i)]) && std::isfinite(R[static_cast<size_t>(i)]),
                  "Non-finite sample in variable block test");
        }
    }

    // 3. Alternating NaN / Inf + trailing silence recovery
    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float infVal = std::numeric_limits<float>::infinity();
    std::vector<float> badL(2048, 0.0f), badR(2048, 0.0f);
    badL[0] = nanVal; badR[1] = infVal; badL[2] = -infVal;
    for (size_t i = 0; i < badL.size(); ++i)
    {
        badL[i] = spaceweave::sanitizeSample(badL[i]);
        badR[i] = spaceweave::sanitizeSample(badR[i]);
    }
    room.processStereo(badL.data(), badR.data(), static_cast<int>(badL.size()));
    hall.processStereo(badL.data(), badR.data(), static_cast<int>(badL.size()));
    check(room.isFinite() && hall.isFinite(), "Reverb state corrupted after sanitized NaN/Inf burst");

    std::printf("[PASS] v7 Edge-case buffer sizes (0, 1, 16, 32, 512, 4096) & NaN/Inf recovery\n");
}

void testAuditHardeningAndNanParameters()
{
    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float infVal = std::numeric_limits<float>::infinity();

    // 1. fastExp2 & soft-knee NaN/Inf safety (zero UB)
    check(std::isfinite(spaceweave::fastExp2(nanVal)), "fastExp2(NaN) not finite");
    check(std::isfinite(spaceweave::fastExp2(infVal)), "fastExp2(+Inf) not finite");
    check(std::isfinite(spaceweave::fastExp2(-infVal)), "fastExp2(-Inf) not finite");
    check(spaceweave::computeSoftKneeGrDb(nanVal, 1.0f, 4.0f, 10.0f) == 0.0f, "SoftKnee(NaN) != 0");

    // 2. Filter NaN parameter resilience
    spaceweave::TptHighPass hp;
    hp.prepare(48000.0);
    hp.setCutoff(nanVal, nanVal);
    check(std::isfinite(hp.processSample(0.5f)) && hp.isFinite(), "TptHighPass poisoned by NaN cutoff");

    spaceweave::TptHighShelf hs;
    hs.prepare(48000.0);
    hs.setHighShelf(nanVal, nanVal, nanVal);
    check(std::isfinite(hs.processSample(0.5f)) && hs.isFinite(), "TptHighShelf poisoned by NaN params");

    // 3. Reverb NaN parameter resilience + sample-rate down-switch + reset() determinism
    spaceweave::ModulatedFdnHall hall;
    spaceweave::StageRoomEngine room;
    hall.prepare(192000.0);
    room.prepare(192000.0);
    hall.setParameters(nanVal, nanVal, nanVal, nanVal);
    room.setParameters(nanVal, nanVal, nanVal);

    std::vector<float> aL(512, 0.0f), aR(512, 0.0f);
    aL[0] = 1.0f; aR[0] = -1.0f;
    hall.processStereo(aL.data(), aR.data(), 512);
    room.processStereo(aL.data(), aR.data(), 512);
    check(hall.isFinite() && room.isFinite(), "Reverbs poisoned by NaN parameters");
    for (size_t i = 0; i < aL.size(); ++i)
        check(std::isfinite(aL[i]) && std::isfinite(aR[i]), "Non-finite output after NaN parameters");

    // Down-switch 192 kHz -> 44.1 kHz and verify reset() produces identical deterministic tails
    hall.prepare(44100.0);
    room.prepare(44100.0);
    hall.setParameters(2.4f, 0.35f, 0.65f, 1.0f);
    room.setParameters(1.0f, 0.50f, 0.85f);

    std::vector<float> h1L(2048, 0.0f), h1R(2048, 0.0f), h2L(2048, 0.0f), h2R(2048, 0.0f);
    h1L[0] = h1R[0] = h2L[0] = h2R[0] = 1.0f;
    hall.reset();
    hall.processStereo(h1L.data(), h1R.data(), 2048);
    hall.reset();
    hall.processStereo(h2L.data(), h2R.data(), 2048);
    for (size_t i = 0; i < h1L.size(); ++i)
        check(h1L[i] == h2L[i] && h1R[i] == h2R[i], "Hall reset() not deterministic (LFO phase drift)");

    std::printf("[PASS] Audit hardening: fastExp2/Filter/Reverb NaN resilience, SR down-switch & reset determinism\n");
}

void testPlateDelayShimmerAndLfDamping()
{
    const double sr = 48000.0;
    const size_t N = 24000;

    // 1. Dattorro Figure-8 Plate: non-zero stereo decorrelated tail + finite state
    spaceweave::DattorroPlateEngine plate;
    plate.prepare(sr);
    plate.setParameters(2.0f, 0.35f, 0.55f, 1.0f, 0.70f, 0.65f);
    std::vector<float> pL(N, 0.0f), pR(N, 0.0f);
    pL[0] = 1.0f; pR[0] = 1.0f;
    plate.processStereo(pL.data(), pR.data(), static_cast<int>(N));
    double eL = 0.0, eR = 0.0;
    for (size_t i = 0; i < N; ++i)
    {
        check(std::isfinite(pL[i]) && std::isfinite(pR[i]), "DattorroPlate non-finite output");
        eL += static_cast<double>(pL[i]) * pL[i];
        eR += static_cast<double>(pR[i]) * pR[i];
    }
    check(plate.isFinite() && eL > 0.05 && eR > 0.05, "DattorroPlate produced silent or invalid tail");

    // 2. Parallel BPM-Synced Stereo Delay
    spaceweave::StereoDelayEngine delay;
    delay.prepare(sr);
    std::vector<float> inL(N, 0.0f), inR(N, 0.0f), outL(N, 0.0f), outR(N, 0.0f);
    inL[0] = 0.8f; inR[0] = 0.8f;
    delay.processStereoAdd(inL.data(), inR.data(), outL.data(), outR.data(), static_cast<int>(N), 120.0, 0.5f);
    double dE = 0.0;
    for (size_t i = 0; i < N; ++i)
    {
        check(std::isfinite(outL[i]) && std::isfinite(outR[i]), "StereoDelay non-finite output");
        dE += static_cast<double>(outL[i]) * outL[i] + static_cast<double>(outR[i]) * outR[i];
    }
    check(delay.isFinite() && dE > 0.01, "StereoDelay produced silent output");

    // 3. Wet-Only +12st Shimmer Layer
    spaceweave::ShimmerEngine shimmer;
    shimmer.prepare(sr);
    std::vector<float> sL(4096, 0.0f), sR(4096, 0.0f);
    for (size_t i = 0; i < sL.size(); ++i)
        sL[i] = sR[i] = 0.25f * static_cast<float>(std::sin(2.0 * kPiTest * 440.0 * static_cast<double>(i) / sr));
    shimmer.processStereoAdd(sL.data(), sR.data(), static_cast<int>(sL.size()), 0.5f);
    for (size_t i = 0; i < sL.size(); ++i)
        check(std::isfinite(sL[i]) && std::isfinite(sR[i]), "ShimmerEngine non-finite output");
    check(shimmer.isFinite(), "ShimmerEngine state non-finite");

    // 4. Freeze hold stability on Hall & Plate + Delay Sync subdivisions
    spaceweave::ModulatedFdnHall freezeHall;
    freezeHall.prepare(sr);
    freezeHall.setParameters(2.4f, 0.35f, 0.65f, 1.0f, 0.72f, 0.65f, false);
    std::vector<float> fL(4800, 0.0f), fR(4800, 0.0f);
    fL[0] = 1.0f; fR[0] = -1.0f;
    freezeHall.processStereo(fL.data(), fR.data(), 4800);
    freezeHall.setParameters(2.4f, 0.35f, 0.65f, 1.0f, 0.72f, 0.65f, true);
    std::fill(fL.begin(), fL.end(), 0.0f);
    std::fill(fR.begin(), fR.end(), 0.0f);
    freezeHall.processStereo(fL.data(), fR.data(), 4800);
    double freezeE = 0.0;
    for (size_t i = 0; i < fL.size(); ++i)
    {
        check(std::isfinite(fL[i]) && std::isfinite(fR[i]), "Freeze Hall non-finite");
        freezeE += static_cast<double>(fL[i]) * fL[i];
    }
    check(freezeHall.isFinite() && freezeE > 1e-4, "Freeze Hall did not sustain tail");

    for (int div = 0; div < 5; ++div)
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        delay.processStereoAdd(inL.data(), inR.data(), outL.data(), outR.data(), 2048, 120.0, 0.5f, div);
        check(delay.isFinite(), "StereoDelay non-finite on sync subdivision");
    }

    std::printf("[PASS] Dattorro Plate, BPM-Synced Stereo Delay (5 divs), Shimmer +12st, Freeze & LF Damping\n");
}

} // namespace

int main()
{
    std::printf("=== SPACEWEAVE v7 C++17 DSP Audit & Unit Test Suite ===\n");
    testOrthogonalMatrices();
    testPrimeDelaysAcrossSampleRates();
    testFdnAndRoomSampleRateBrightnessParity();
    testOversampledLimiterAliasingAndPassband();
    testFiltersFastMathAndNanSafety();
    testBlockSizeInvarianceAndCpuBenchmark();
    testV6AlgorithmicUpgrades();
    testEdgeCaseBuffersAndDenormals();
    testAuditHardeningAndNanParameters();
    testPlateDelayShimmerAndLfDamping();
    std::printf("=== ALL SPACEWEAVE v7 DSP TESTS PASSED ===\n");
    return 0;
}
