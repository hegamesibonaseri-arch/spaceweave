#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>

namespace spaceweave
{

// ============================================================================
// Optional Zero-Latency Partitioned Convolution Scoring-Stage IR Engine
// (Cinematic Secrets Tip 1 & Tip 13: Altiverb / 7th Heaven Layer 1)
// - Thread-safe background IR loading via juce::dsp::Convolution
// - Computes a 128-bin stereo peak waveform preview for ANY loaded WAV/AIFF/FLAC
// ============================================================================
class ConvolutionStageEngine
{
public:
    static constexpr size_t kPreviewBins = 128;

    struct IrPreview
    {
        bool valid = false;
        double durationSec = 0.0;
        double sampleRate = 0.0;
        juce::String name;
        std::array<float, kPreviewBins> peaksL {};
        std::array<float, kPreviewBins> peaksR {};
    };

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        convolution.prepare(spec);
        trueStereoL.prepare(spec);
        trueStereoR.prepare(spec);
        tsBufL.setSize(2, static_cast<int>(std::max<juce::uint32>(64u, spec.maximumBlockSize)), false, true, true);
        tsBufR.setSize(2, static_cast<int>(std::max<juce::uint32>(64u, spec.maximumBlockSize)), false, true, true);
    }

    void reset() noexcept
    {
        convolution.reset();
        trueStereoL.reset();
        trueStereoR.reset();
    }

    bool loadImpulseResponseFile(const juce::File& file)
    {
        if (!file.existsAsFile())
            return false;

        bool loaded4Ch = false;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (auto reader = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(file)))
        {
            // True-Stereo 4-channel IR (ch0=L->L, ch1=L->R, ch2=R->L, ch3=R->R)
            if (reader->numChannels >= 4 && reader->lengthInSamples > 0 && reader->sampleRate > 0.0)
            {
                const int len = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, static_cast<int64_t>(reader->sampleRate * 15.0)));
                juce::AudioBuffer<float> raw4(4, len);
                reader->read(&raw4, 0, len, 0, true, true);

                juce::AudioBuffer<float> irL(2, len);
                juce::AudioBuffer<float> irR(2, len);
                irL.copyFrom(0, 0, raw4, 0, 0, len);
                irL.copyFrom(1, 0, raw4, 1, 0, len);
                irR.copyFrom(0, 0, raw4, 2, 0, len);
                irR.copyFrom(1, 0, raw4, 3, 0, len);

                trueStereoL.loadImpulseResponse(std::move(irL), reader->sampleRate,
                                                juce::dsp::Convolution::Stereo::yes,
                                                juce::dsp::Convolution::Trim::yes,
                                                juce::dsp::Convolution::Normalise::yes);
                trueStereoR.loadImpulseResponse(std::move(irR), reader->sampleRate,
                                                juce::dsp::Convolution::Stereo::yes,
                                                juce::dsp::Convolution::Trim::yes,
                                                juce::dsp::Convolution::Normalise::yes);
                loaded4Ch = true;
            }
        }

        if (!loaded4Ch)
        {
            convolution.loadImpulseResponse(file,
                                            juce::dsp::Convolution::Stereo::yes,
                                            juce::dsp::Convolution::Trim::yes,
                                            0,
                                            juce::dsp::Convolution::Normalise::yes);
        }

        isTrueStereo4Ch.store(loaded4Ch, std::memory_order_release);
        loadedPath = file.getFullPathName();
        loadedName = file.getFileNameWithoutExtension() + (loaded4Ch ? " [4ch TS]" : "");
        computePreview(file);
        irLoaded.store(true, std::memory_order_release);
        return true;
    }

    void clearImpulseResponse()
    {
        irLoaded.store(false, std::memory_order_release);
        isTrueStereo4Ch.store(false, std::memory_order_release);
        loadedPath.clear();
        loadedName.clear();
        preview = {};
    }

    bool hasLoadedIr() const noexcept
    {
        if (!irLoaded.load(std::memory_order_acquire))
            return false;
        return isTrueStereo4Ch.load(std::memory_order_acquire)
            ? (trueStereoL.getCurrentIRSize() > 0 && trueStereoR.getCurrentIRSize() > 0)
            : (convolution.getCurrentIRSize() > 0);
    }

    juce::String getLoadedIrPath() const { return loadedPath; }
    juce::String getLoadedIrName() const { return loadedName; }
    const IrPreview& getPreview() const noexcept { return preview; }

    void processStereo(juce::AudioBuffer<float>& stereoBuffer, int numSamples) noexcept
    {
        if (!hasLoadedIr() || numSamples <= 0)
            return;

        if (isTrueStereo4Ch.load(std::memory_order_acquire) && numSamples <= tsBufL.getNumSamples())
        {
            const float* inL = stereoBuffer.getReadPointer(0);
            const float* inR = stereoBuffer.getReadPointer(1);
            tsBufL.copyFrom(0, 0, inL, numSamples);
            tsBufL.copyFrom(1, 0, inL, numSamples);
            tsBufR.copyFrom(0, 0, inR, numSamples);
            tsBufR.copyFrom(1, 0, inR, numSamples);

            auto blkL = juce::dsp::AudioBlock<float>(tsBufL).getSubBlock(0, static_cast<size_t>(numSamples));
            auto blkR = juce::dsp::AudioBlock<float>(tsBufR).getSubBlock(0, static_cast<size_t>(numSamples));
            trueStereoL.process(juce::dsp::ProcessContextReplacing<float>(blkL));
            trueStereoR.process(juce::dsp::ProcessContextReplacing<float>(blkR));

            float* outL = stereoBuffer.getWritePointer(0);
            float* outR = stereoBuffer.getWritePointer(1);
            const float* l2l = tsBufL.getReadPointer(0);
            const float* l2r = tsBufL.getReadPointer(1);
            const float* r2l = tsBufR.getReadPointer(0);
            const float* r2r = tsBufR.getReadPointer(1);
            for (int i = 0; i < numSamples; ++i)
            {
                outL[i] = 0.5f * (l2l[i] + r2l[i]);
                outR[i] = 0.5f * (l2r[i] + r2r[i]);
            }
            return;
        }

        juce::dsp::AudioBlock<float> block(stereoBuffer);
        auto sub = block.getSubBlock(0, static_cast<size_t>(numSamples));
        juce::dsp::ProcessContextReplacing<float> ctx(sub);
        convolution.process(ctx);
    }

private:
    void computePreview(const juce::File& file)
    {
        IrPreview p;
        p.name = file.getFileNameWithoutExtension();

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (auto reader = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(file)))
        {
            const int64_t totalSamples = reader->lengthInSamples;
            const int numCh = static_cast<int>(std::min<unsigned int>(2u, reader->numChannels));
            if (totalSamples > 0 && numCh > 0 && reader->sampleRate > 0.0)
            {
                p.sampleRate  = reader->sampleRate;
                p.durationSec = static_cast<double>(totalSamples) / reader->sampleRate;

                const int readLen = static_cast<int>(std::min<int64_t>(totalSamples, static_cast<int64_t>(reader->sampleRate * 12.0)));
                juce::AudioBuffer<float> tmp(numCh, readLen);
                reader->read(&tmp, 0, readLen, 0, true, numCh > 1);

                float maxPeak = 1e-6f;
                for (size_t b = 0; b < kPreviewBins; ++b)
                {
                    const int s0 = static_cast<int>((b * static_cast<size_t>(readLen)) / kPreviewBins);
                    const int s1 = std::max(s0 + 1, static_cast<int>(((b + 1) * static_cast<size_t>(readLen)) / kPreviewBins));
                    float pkL = 0.0f, pkR = 0.0f;
                    const float* ptrL = tmp.getReadPointer(0);
                    const float* ptrR = tmp.getReadPointer(numCh > 1 ? 1 : 0);
                    for (int i = s0; i < std::min(s1, readLen); ++i)
                    {
                        pkL = std::max(pkL, std::abs(ptrL[i]));
                        pkR = std::max(pkR, std::abs(ptrR[i]));
                    }
                    p.peaksL[b] = pkL;
                    p.peaksR[b] = pkR;
                    maxPeak = std::max(maxPeak, std::max(pkL, pkR));
                }

                const float invPeak = 1.0f / maxPeak;
                for (size_t b = 0; b < kPreviewBins; ++b)
                {
                    // Slight sqrt compression so quiet reverb tails remain clearly visible
                    p.peaksL[b] = std::sqrt(std::clamp(p.peaksL[b] * invPeak, 0.0f, 1.0f));
                    p.peaksR[b] = std::sqrt(std::clamp(p.peaksR[b] * invPeak, 0.0f, 1.0f));
                }
                p.valid = true;
            }
        }
        preview = p;
    }

    juce::dsp::Convolution convolution;
    juce::dsp::Convolution trueStereoL;
    juce::dsp::Convolution trueStereoR;
    juce::AudioBuffer<float> tsBufL, tsBufR;
    std::atomic<bool> irLoaded { false };
    std::atomic<bool> isTrueStereo4Ch { false };
    juce::String loadedPath;
    juce::String loadedName;
    IrPreview preview {};
};

} // namespace spaceweave
