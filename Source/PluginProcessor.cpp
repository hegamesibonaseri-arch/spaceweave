#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
struct PresetDef
{
    const char* name;
    float stageRoom, roomHall, hallDecay, riderDepth, preHpf, hiShelf, deEss, deMud, leadDuck, preDelay;
    float hallDamping, hallModDepth, stereoWidth;
};

constexpr std::array<PresetDef, 10> kFactoryPresets {{
    { "01 Strings Legato Hall",         0.48f, 0.68f, 2.60f, 0.55f, 340.0f, -2.5f, 0.25f, 0.50f, 0.25f, 28.0f, 0.34f, 0.68f, 1.00f },
    { "02 Strings Shorts Ostinato",     0.42f, 0.45f, 1.90f, 0.40f, 380.0f, -2.0f, 0.30f, 0.55f, 0.35f, 16.0f, 0.40f, 0.42f, 0.90f },
    { "03 Brass & Winds Stage Hall",    0.55f, 0.60f, 2.40f, 0.50f, 320.0f, -3.0f, 0.40f, 0.50f, 0.30f, 24.0f, 0.36f, 0.55f, 0.95f },
    { "04 Percussion & Pulses Room",    0.62f, 0.28f, 1.35f, 0.35f, 225.0f, -1.5f, 0.35f, 0.60f, 0.20f, 10.0f, 0.48f, 0.22f, 0.85f },
    { "05 Lead / Dialogue Dry Room",    0.30f, 0.20f, 0.85f, 0.25f, 260.0f, -1.0f, 0.55f, 0.40f, 0.45f,  8.0f, 0.58f, 0.15f, 0.68f },
    { "06 Choir & Pads Wide Hall",      0.58f, 0.82f, 3.45f, 0.65f, 360.0f, -3.5f, 0.45f, 0.55f, 0.20f, 36.0f, 0.46f, 0.82f, 1.00f },
    { "07 Vocal Intimate Close",        0.38f, 0.32f, 1.25f, 0.45f, 280.0f, -2.0f, 0.65f, 0.45f, 0.45f, 14.0f, 0.52f, 0.30f, 0.76f },
    { "08 Vocal Pop / Hybrid Lead",     0.46f, 0.54f, 2.05f, 0.55f, 310.0f, -2.5f, 0.72f, 0.50f, 0.50f, 22.0f, 0.30f, 0.58f, 0.94f },
    { "09 Vocal Anthem Swell",          0.56f, 0.78f, 3.15f, 0.72f, 340.0f, -3.0f, 0.68f, 0.55f, 0.35f, 32.0f, 0.32f, 0.78f, 1.00f },
    { "10 Vocal Rhythmic Staccato",     0.44f, 0.30f, 1.15f, 0.40f, 300.0f, -1.5f, 0.62f, 0.50f, 0.55f, 12.0f, 0.44f, 0.20f, 0.78f }
}};
} // namespace

SpaceweaveAudioProcessor::SpaceweaveAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "SPACEWEAVE_STATE", createParameterLayout())
{
    pStageRoom     = apvts.getRawParameterValue("stageRoom");
    pRoomHallBlend = apvts.getRawParameterValue("roomHallBlend");
    pHallDecay     = apvts.getRawParameterValue("hallDecay");
    pRiderDepth    = apvts.getRawParameterValue("riderDepth");
    pPreHpfHz      = apvts.getRawParameterValue("preHpfHz");
    pHiShelfDb     = apvts.getRawParameterValue("hiShelfDb");
    pDeEssAmount   = apvts.getRawParameterValue("deEssAmount");
    pDeMudAmount   = apvts.getRawParameterValue("deMudAmount");
    pLeadDuck      = apvts.getRawParameterValue("leadDuck");
    pPreDelayMs    = apvts.getRawParameterValue("preDelayMs");
    pWetMix        = apvts.getRawParameterValue("wetMix");
    pWetBusMode    = apvts.getRawParameterValue("wetBusMode");
    pBypass        = apvts.getRawParameterValue("bypass");
    pEmotionCue    = apvts.getRawParameterValue("emotionCue");
    pHallDamping   = apvts.getRawParameterValue("hallDamping");
    pHallModDepth  = apvts.getRawParameterValue("hallModDepth");
    pStereoWidth   = apvts.getRawParameterValue("stereoWidth");

    bypassParam = apvts.getParameter("bypass");
    presetParams = {
        apvts.getParameter("stageRoom"),
        apvts.getParameter("roomHallBlend"),
        apvts.getParameter("hallDecay"),
        apvts.getParameter("riderDepth"),
        apvts.getParameter("preHpfHz"),
        apvts.getParameter("hiShelfDb"),
        apvts.getParameter("deEssAmount"),
        apvts.getParameter("deMudAmount"),
        apvts.getParameter("leadDuck"),
        apvts.getParameter("preDelayMs"),
        apvts.getParameter("hallDamping"),
        apvts.getParameter("hallModDepth"),
        apvts.getParameter("stereoWidth")
    };
}

SpaceweaveAudioProcessor::~SpaceweaveAudioProcessor()
{
    pendingHostPresetNotify.store(-1, std::memory_order_release);
    cancelPendingUpdate();
}

juce::AudioProcessorValueTreeState::ParameterLayout SpaceweaveAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "stageRoom",     1 }, "Stage Room",      0.0f, 1.0f, 0.48f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "roomHallBlend", 1 }, "Room / Hall",     0.0f, 1.0f, 0.68f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "hallDecay",     1 }, "Hall Decay",      juce::NormalisableRange<float>(0.4f, 4.5f, 0.01f, 0.65f), 2.60f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "riderDepth",    1 }, "Rider Depth",     0.0f, 1.0f, 0.55f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "preHpfHz",      1 }, "Pre-HPF Hz",      juce::NormalisableRange<float>(40.0f, 800.0f, 1.0f, 0.5f), 340.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "hiShelfDb",     1 }, "High Shelf dB",  -12.0f, 3.0f, -2.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "deEssAmount",   1 }, "De-Ess (6.8kHz)", 0.0f, 1.0f, 0.25f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "deMudAmount",   1 }, "Dynamic De-Mud",  0.0f, 1.0f, 0.50f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "leadDuck",      1 }, "Lead Ducking",    0.0f, 1.0f, 0.25f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "preDelayMs",    1 }, "Pre-Delay ms",    0.0f, 120.0f, 28.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "wetMix",        1 }, "Wet Mix",         0.0f, 1.0f, 0.35f));
    params.push_back(std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "wetBusMode",    1 }, "100% Wet Bus",    true));
    params.push_back(std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass",        1 }, "Bypass",          false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "emotionCue",   1 }, "Emotion Cue",
        juce::StringArray { "Intimate", "Tension", "Warmth", "Lift", "Epic Swell", "Ethereal" }, 2));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "hallDamping",   1 }, "Hall Damping",    0.0f, 0.95f, 0.34f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "hallModDepth",  1 }, "Hall Modulation", 0.0f, 1.0f,  0.68f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "stereoWidth",   1 }, "Stereo Width",    0.0f, 1.0f,  1.00f));

    return { params.begin(), params.end() };
}

void SpaceweaveAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::max(1, samplesPerBlock));
    spec.numChannels = static_cast<juce::uint32>(std::max(1, getTotalNumOutputChannels()));
    dspChain.prepare(spec);
    setLatencySamples(0);
}

void SpaceweaveAudioProcessor::releaseResources()
{
    dspChain.reset();
}

bool SpaceweaveAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    const auto mainIn  = layouts.getMainInputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;
    if (mainIn != juce::AudioChannelSet::mono() && mainIn != juce::AudioChannelSet::stereo())
        return false;
    return true;
}

void SpaceweaveAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    timelineEngine.updateFromPlayHead(getPlayHead(), buffer.getNumSamples(), getSampleRate());

    spaceweave::DspParameters p;
    p.stageRoom     = pStageRoom->load(std::memory_order_relaxed);
    p.roomHallBlend = pRoomHallBlend->load(std::memory_order_relaxed);
    p.hallDecay     = pHallDecay->load(std::memory_order_relaxed);
    p.riderDepth    = pRiderDepth->load(std::memory_order_relaxed);
    p.preHpfHz      = pPreHpfHz->load(std::memory_order_relaxed);
    p.hiShelfDb     = pHiShelfDb->load(std::memory_order_relaxed);
    p.deEssAmount   = pDeEssAmount->load(std::memory_order_relaxed);
    p.deMudAmount   = pDeMudAmount->load(std::memory_order_relaxed);
    p.leadDuck      = pLeadDuck->load(std::memory_order_relaxed);
    p.preDelayMs    = pPreDelayMs->load(std::memory_order_relaxed);
    p.wetMix        = pWetMix->load(std::memory_order_relaxed);
    p.wetBusMode    = pWetBusMode->load(std::memory_order_relaxed) >= 0.5f;
    p.bypassed      = pBypass->load(std::memory_order_relaxed) >= 0.5f;
    const float rawCue = pEmotionCue->load(std::memory_order_relaxed);
    p.emotionCue    = std::isfinite(rawCue) ? juce::roundToInt(rawCue) : 2;
    p.hallDamping   = pHallDamping->load(std::memory_order_relaxed);
    p.hallModDepth  = pHallModDepth->load(std::memory_order_relaxed);
    p.stereoWidth   = pStereoWidth->load(std::memory_order_relaxed);

    dspChain.processBlock(buffer, p, timelineEngine, telemetry,
                          getTotalNumInputChannels(), getTotalNumOutputChannels());
}

void SpaceweaveAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    timelineEngine.updateFromPlayHead(getPlayHead(), buffer.getNumSamples(), getSampleRate());
    dspChain.processBypassedBlock(buffer, telemetry,
                                  getTotalNumInputChannels(), getTotalNumOutputChannels());
}

void SpaceweaveAudioProcessor::applyPresetParameters(int index, bool notifyHost)
{
    const auto& preset = kFactoryPresets[static_cast<size_t>(index)];
    const std::array<float, 13> vals {
        preset.stageRoom,
        preset.roomHall,
        preset.hallDecay,
        preset.riderDepth,
        preset.preHpf,
        preset.hiShelf,
        preset.deEss,
        preset.deMud,
        preset.leadDuck,
        preset.preDelay,
        preset.hallDamping,
        preset.hallModDepth,
        preset.stereoWidth
    };

    for (size_t i = 0; i < presetParams.size(); ++i)
    {
        if (auto* param = presetParams[i])
        {
            const float norm = param->convertTo0to1(vals[i]);
            if (notifyHost)
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(norm);
                param->endChangeGesture();
            }
            else
            {
                param->setValue(norm);
            }
        }
    }
}

void SpaceweaveAudioProcessor::handleAsyncUpdate()
{
    const int idx = pendingHostPresetNotify.exchange(-1, std::memory_order_acq_rel);
    if (idx >= 0 && idx < static_cast<int>(kFactoryPresets.size()))
    {
        applyPresetParameters(idx, true);
        updateHostDisplay(ChangeDetails().withProgramChanged(true));
    }
}

void SpaceweaveAudioProcessor::setCurrentProgram(int index)
{
    const int clamped = juce::jlimit(0, static_cast<int>(kFactoryPresets.size()) - 1, index);
    currentPresetIndex.store(clamped, std::memory_order_relaxed);

    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        pendingHostPresetNotify.store(-1, std::memory_order_release);
        cancelPendingUpdate();
        applyPresetParameters(clamped, true);
    }
    else
    {
        // Lock-free & allocation-free immediate update for real-time audio / worker threads,
        // followed by a pre-allocated AsyncUpdater notification on the message thread.
        applyPresetParameters(clamped, false);
        pendingHostPresetNotify.store(clamped, std::memory_order_release);
        triggerAsyncUpdate();
    }
}

const juce::String SpaceweaveAudioProcessor::getProgramName(int index)
{
    const int clamped = juce::jlimit(0, static_cast<int>(kFactoryPresets.size()) - 1, index);
    return kFactoryPresets[static_cast<size_t>(clamped)].name;
}

void SpaceweaveAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("activePresetIndex", currentPresetIndex.load(std::memory_order_relaxed), nullptr);
    timelineEngine.saveToValueTree(state);

    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void SpaceweaveAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        if (xml->hasTagName(apvts.state.getType()))
        {
            // Prevent any previously queued preset notification from overwriting restored state
            pendingHostPresetNotify.store(-1, std::memory_order_release);
            cancelPendingUpdate();

            auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            timelineEngine.loadFromValueTree(tree);
            if (tree.hasProperty("activePresetIndex"))
            {
                const int restoredIdx = juce::jlimit(0, static_cast<int>(kFactoryPresets.size()) - 1,
                                                     static_cast<int>(tree.getProperty("activePresetIndex")));
                currentPresetIndex.store(restoredIdx, std::memory_order_relaxed);
            }
        }
    }
}

juce::AudioProcessorEditor* SpaceweaveAudioProcessor::createEditor()
{
    return new SpaceweaveAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SpaceweaveAudioProcessor();
}
