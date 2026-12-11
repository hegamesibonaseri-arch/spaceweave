#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

class TimelineCurveEngine
{
public:
    static constexpr int kTotalBins = 320; // 20 subdivisions per bar across 16 bars

    static_assert(std::atomic<float>::is_always_lock_free,  "std::atomic<float> must be lock-free for real-time audio");
    static_assert(std::atomic<double>::is_always_lock_free, "std::atomic<double> must be lock-free for real-time audio");

    enum class Mode { LiveWrite = 0, ReadEdit = 1 };

    struct HostTelemetry
    {
        bool isPlaying = false;
        bool isLooping = false;
        double bpm = 120.0;
        double ppqPosition = 0.0;
        double loopStartPpq = 0.0;
        double loopEndPpq = 32.0;
        int timeSigNumerator = 4;
        int timeSigDenominator = 4;
    };

    TimelineCurveEngine()
    {
        for (auto& bin : curveDb)
            bin.store(0.0f, std::memory_order_relaxed);
    }

    void updateFromPlayHead(juce::AudioPlayHead* playHead, int numSamples, double sampleRate) noexcept
    {
        HostTelemetry info;
        bool hasHostPosition = false;

        if (playHead != nullptr)
        {
            if (auto pos = playHead->getPosition())
            {
                hasHostPosition = true;
                info.isPlaying = pos->getIsPlaying();
                info.isLooping = pos->getIsLooping();
                if (auto bpmVal = pos->getBpm())
                    info.bpm = (std::isfinite(*bpmVal) && *bpmVal > 10.0) ? *bpmVal : 120.0;
                if (auto ppqVal = pos->getPpqPosition())
                    info.ppqPosition = std::isfinite(*ppqVal) ? *ppqVal : 0.0;
                if (auto loopPoints = pos->getLoopPoints())
                {
                    info.loopStartPpq = std::isfinite(loopPoints->ppqStart) ? loopPoints->ppqStart : 0.0;
                    info.loopEndPpq   = std::isfinite(loopPoints->ppqEnd)   ? loopPoints->ppqEnd   : 32.0;
                }
                if (auto ts = pos->getTimeSignature())
                {
                    info.timeSigNumerator   = std::max(1, ts->numerator);
                    info.timeSigDenominator = std::max(1, ts->denominator);
                }
            }
        }

        if (!hasHostPosition)
        {
            info.bpm = fallbackBpm.load(std::memory_order_relaxed);
            info.isPlaying = fallbackPlaying.load(std::memory_order_relaxed);
            info.timeSigNumerator = timeSigNumerator.load(std::memory_order_relaxed);
            info.timeSigDenominator = timeSigDenominator.load(std::memory_order_relaxed);

            double ppq = currentPpq.load(std::memory_order_relaxed);
            if (info.isPlaying && std::isfinite(sampleRate) && sampleRate > 0.0)
            {
                const double quartersPerSec = info.bpm / 60.0;
                ppq += (static_cast<double>(numSamples) / sampleRate) * quartersPerSec;
                const double qPerBar = static_cast<double>(info.timeSigNumerator) * (4.0 / static_cast<double>(info.timeSigDenominator));
                const double maxPpq = static_cast<double>(songBars.load(std::memory_order_relaxed)) * qPerBar;
                if (maxPpq > 0.0 && ppq >= maxPpq)
                    ppq = std::fmod(ppq, maxPpq);
            }
            info.ppqPosition = ppq;
        }

        currentPpq.store(info.ppqPosition, std::memory_order_relaxed);
        currentBpm.store(info.bpm, std::memory_order_relaxed);
        hostPlaying.store(info.isPlaying, std::memory_order_relaxed);
        hostLooping.store(info.isLooping, std::memory_order_relaxed);
        loopStartPpq.store(info.loopStartPpq, std::memory_order_relaxed);
        loopEndPpq.store(info.loopEndPpq, std::memory_order_relaxed);
        timeSigNumerator.store(info.timeSigNumerator, std::memory_order_relaxed);
        timeSigDenominator.store(info.timeSigDenominator, std::memory_order_relaxed);
    }

    double getQuartersPerBar() const noexcept
    {
        const int num = std::max(1, timeSigNumerator.load(std::memory_order_relaxed));
        const int den = std::max(1, timeSigDenominator.load(std::memory_order_relaxed));
        return static_cast<double>(num) * (4.0 / static_cast<double>(den));
    }

    double ppqToFractionalBin(double ppq) const noexcept
    {
        const int bars = songBars.load(std::memory_order_relaxed);
        const double totalQuarters = static_cast<double>(bars) * getQuartersPerBar();
        if (totalQuarters <= 0.0 || !std::isfinite(ppq))
            return 0.0;

        double wrappedPpq = std::fmod(ppq, totalQuarters);
        if (wrappedPpq < 0.0)
            wrappedPpq += totalQuarters;

        const double norm = wrappedPpq / totalQuarters;
        const double fracBin = norm * static_cast<double>(kTotalBins);
        return std::clamp(fracBin, 0.0, static_cast<double>(kTotalBins) - 1e-6);
    }

    int ppqToBinIndex(double ppq) const noexcept
    {
        const int bin = static_cast<int>(std::floor(ppqToFractionalBin(ppq)));
        return juce::jlimit(0, kTotalBins - 1, bin);
    }

    float processRideAtPpq(double ppq, float computedRiderDb) noexcept
    {
        const double fracBin = ppqToFractionalBin(ppq);
        const int b0 = juce::jlimit(0, kTotalBins - 1, static_cast<int>(std::floor(fracBin)));
        const int b1 = (b0 + 1) % kTotalBins;
        const float alpha = static_cast<float>(fracBin - std::floor(fracBin));

        currentBin.store(b0, std::memory_order_relaxed);

        const float safeComputed = std::isfinite(computedRiderDb) ? juce::jlimit(-12.0f, 9.0f, computedRiderDb) : 0.0f;
        if (mode.load(std::memory_order_relaxed) == Mode::LiveWrite)
        {
            if (hostPlaying.load(std::memory_order_relaxed))
                curveDb[static_cast<size_t>(b0)].store(safeComputed, std::memory_order_relaxed);
            return safeComputed;
        }

        const float v0 = curveDb[static_cast<size_t>(b0)].load(std::memory_order_relaxed);
        const float v1 = curveDb[static_cast<size_t>(b1)].load(std::memory_order_relaxed);
        return v0 + alpha * (v1 - v0);
    }

    float processRideAtCurrentPpq(float computedRiderDb) noexcept
    {
        return processRideAtPpq(currentPpq.load(std::memory_order_relaxed), computedRiderDb);
    }

    void setBinDb(int bin, float db) noexcept
    {
        if (bin >= 0 && bin < kTotalBins)
        {
            const float safe = std::isfinite(db) ? juce::jlimit(-12.0f, 9.0f, db) : 0.0f;
            curveDb[static_cast<size_t>(bin)].store(safe, std::memory_order_relaxed);
        }
    }

    float getBinDb(int bin) const noexcept
    {
        if (bin >= 0 && bin < kTotalBins)
            return curveDb[static_cast<size_t>(bin)].load(std::memory_order_relaxed);
        return 0.0f;
    }

    void setTimeSignature(int numerator, int denominator) noexcept
    {
        timeSigNumerator.store(std::max(1, numerator), std::memory_order_relaxed);
        timeSigDenominator.store(std::max(1, denominator), std::memory_order_relaxed);
    }

    int getTimeSigNumerator() const noexcept { return timeSigNumerator.load(std::memory_order_relaxed); }
    int getTimeSigDenominator() const noexcept { return timeSigDenominator.load(std::memory_order_relaxed); }

    void setMode(Mode newMode) noexcept
    {
        const Mode safe = (newMode == Mode::ReadEdit) ? Mode::ReadEdit : Mode::LiveWrite;
        mode.store(safe, std::memory_order_relaxed);
    }
    Mode getMode() const noexcept { return mode.load(std::memory_order_relaxed); }

    void setFallbackTransport(bool playing, double bpm = 120.0) noexcept
    {
        fallbackPlaying.store(playing, std::memory_order_relaxed);
        const double safeBpm = (std::isfinite(bpm) && bpm > 10.0) ? bpm : 120.0;
        fallbackBpm.store(safeBpm, std::memory_order_relaxed);
    }

    void setSongBars(int bars) noexcept { songBars.store(juce::jlimit(4, 32, bars), std::memory_order_relaxed); }
    int getSongBars() const noexcept { return songBars.load(std::memory_order_relaxed); }

    double getCurrentPpq() const noexcept { return currentPpq.load(std::memory_order_relaxed); }
    double getCurrentBpm() const noexcept { return currentBpm.load(std::memory_order_relaxed); }
    int getCurrentBin() const noexcept { return currentBin.load(std::memory_order_relaxed); }
    bool isHostPlaying() const noexcept { return hostPlaying.load(std::memory_order_relaxed); }
    bool isHostLooping() const noexcept { return hostLooping.load(std::memory_order_relaxed); }
    double getLoopStartPpq() const noexcept { return loopStartPpq.load(std::memory_order_relaxed); }
    double getLoopEndPpq() const noexcept { return loopEndPpq.load(std::memory_order_relaxed); }

    void saveToValueTree(juce::ValueTree& tree) const
    {
        std::array<float, kTotalBins> snapshot {};
        for (size_t i = 0; i < static_cast<size_t>(kTotalBins); ++i)
            snapshot[i] = curveDb[i].load(std::memory_order_relaxed);

        juce::MemoryBlock block(snapshot.data(), sizeof(float) * kTotalBins);
        tree.setProperty("timelineCurveData", block.toBase64Encoding(), nullptr);
        tree.setProperty("timelineSongBars", songBars.load(std::memory_order_relaxed), nullptr);
        tree.setProperty("timelineMode", static_cast<int>(mode.load(std::memory_order_relaxed)), nullptr);
    }

    void loadFromValueTree(const juce::ValueTree& tree)
    {
        if (tree.hasProperty("timelineCurveData"))
        {
            juce::MemoryBlock block;
            if (block.fromBase64Encoding(tree.getProperty("timelineCurveData").toString())
                && block.getSize() == sizeof(float) * kTotalBins)
            {
                std::array<float, kTotalBins> snapshot {};
                std::memcpy(snapshot.data(), block.getData(), sizeof(float) * kTotalBins);
                for (size_t i = 0; i < static_cast<size_t>(kTotalBins); ++i)
                {
                    const float safe = std::isfinite(snapshot[i]) ? juce::jlimit(-12.0f, 9.0f, snapshot[i]) : 0.0f;
                    curveDb[i].store(safe, std::memory_order_relaxed);
                }
            }
        }
        if (tree.hasProperty("timelineSongBars"))
            setSongBars(static_cast<int>(tree.getProperty("timelineSongBars")));
        if (tree.hasProperty("timelineMode"))
        {
            const int rawMode = static_cast<int>(tree.getProperty("timelineMode"));
            setMode(rawMode == static_cast<int>(Mode::ReadEdit) ? Mode::ReadEdit : Mode::LiveWrite);
        }
    }

private:
    std::array<std::atomic<float>, kTotalBins> curveDb {};
    std::atomic<Mode> mode { Mode::LiveWrite };
    std::atomic<int> songBars { 8 };
    std::atomic<int> currentBin { 0 };
    std::atomic<double> currentPpq { 0.0 };
    std::atomic<double> currentBpm { 120.0 };
    std::atomic<double> loopStartPpq { 0.0 };
    std::atomic<double> loopEndPpq { 32.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<bool> hostLooping { false };
    std::atomic<int> timeSigNumerator { 4 };
    std::atomic<int> timeSigDenominator { 4 };
    std::atomic<double> fallbackBpm { 120.0 };
    std::atomic<bool> fallbackPlaying { false };
};
