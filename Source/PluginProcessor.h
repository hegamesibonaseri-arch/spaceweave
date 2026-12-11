#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <memory>
#include "DspChain.h"
#include "TimelineCurveEngine.h"

class SpaceweaveAudioProcessor : public juce::AudioProcessor,
                                 private juce::AsyncUpdater
{
public:
    SpaceweaveAudioProcessor();
    ~SpaceweaveAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.7; }

    int getNumPrograms() override { return 10; }
    int getCurrentProgram() override { return currentPresetIndex.load(std::memory_order_relaxed); }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getApvts() noexcept { return apvts; }
    TimelineCurveEngine& getTimelineEngine() noexcept { return timelineEngine; }
    const TimelineCurveEngine& getTimelineEngine() const noexcept { return timelineEngine; }
    const spaceweave::TelemetrySnapshot& getTelemetry() const noexcept { return telemetry; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void applyPresetParameters(int index, bool notifyHost);
    void handleAsyncUpdate() override;

    juce::AudioProcessorValueTreeState apvts;
    spaceweave::SpaceweaveDspChain dspChain;
    TimelineCurveEngine timelineEngine;
    spaceweave::TelemetrySnapshot telemetry;

    std::atomic<int> currentPresetIndex { 0 };
    std::atomic<int> pendingHostPresetNotify { -1 };

    juce::RangedAudioParameter* bypassParam = nullptr;
    std::array<juce::RangedAudioParameter*, 13> presetParams {};

    std::atomic<float>* pStageRoom     = nullptr;
    std::atomic<float>* pRoomHallBlend = nullptr;
    std::atomic<float>* pHallDecay     = nullptr;
    std::atomic<float>* pRiderDepth    = nullptr;
    std::atomic<float>* pPreHpfHz      = nullptr;
    std::atomic<float>* pHiShelfDb     = nullptr;
    std::atomic<float>* pDeEssAmount   = nullptr;
    std::atomic<float>* pDeMudAmount   = nullptr;
    std::atomic<float>* pLeadDuck      = nullptr;
    std::atomic<float>* pPreDelayMs    = nullptr;
    std::atomic<float>* pWetMix        = nullptr;
    std::atomic<float>* pWetBusMode    = nullptr;
    std::atomic<float>* pBypass        = nullptr;
    std::atomic<float>* pEmotionCue    = nullptr;
    std::atomic<float>* pHallDamping   = nullptr;
    std::atomic<float>* pHallModDepth  = nullptr;
    std::atomic<float>* pStereoWidth   = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpaceweaveAudioProcessor)
};
