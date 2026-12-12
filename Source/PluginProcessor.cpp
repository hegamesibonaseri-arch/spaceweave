#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
struct PresetDef
{
    const char* name;
    float stageRoom, roomHall, hallDecay, riderDepth, preHpf, hiShelf, deEss, deMud, leadDuck, preDelay;
    float hallDamping, hallModDepth, stereoWidth;
    float engineMode, lfDamping, roomDepth, bloomDiff, delayMix, shimmerAmount, emotionCue;
};

constexpr std::array<PresetDef, 10> kFactoryPresets {{
    //                                  room   r/h    dec    ride   hpf     shlf   deEss  deMud  duck   preD   damp   mod    wid    eng  lfD   dep   blm   dly   shm   cue
    { "01 Strings Legato Hall",         0.48f, 0.68f, 2.60f, 0.55f, 200.0f, -2.5f, 0.25f, 0.50f, 0.25f, 28.0f, 0.34f, 0.68f, 1.00f, 0.f, 0.72f, 0.60f, 0.65f, 0.00f, 0.00f, 2.f },
    { "02 Strings Shorts Ostinato",     0.42f, 0.45f, 1.90f, 0.40f, 280.0f, -2.0f, 0.30f, 0.55f, 0.35f, 16.0f, 0.40f, 0.42f, 0.90f, 0.f, 0.60f, 0.40f, 0.42f, 0.00f, 0.00f, 1.f },
    { "03 Brass & Winds Stage Hall",    0.55f, 0.60f, 2.40f, 0.50f, 180.0f, -2.8f, 0.35f, 0.50f, 0.30f, 24.0f, 0.36f, 0.55f, 0.95f, 0.f, 0.68f, 0.58f, 0.55f, 0.00f, 0.00f, 3.f },
    { "04 Percussion & Pulses Room",    0.62f, 0.34f, 1.25f, 0.35f, 120.0f, -1.5f, 0.30f, 0.55f, 0.20f, 10.0f, 0.42f, 0.28f, 0.88f, 1.f, 0.50f, 0.35f, 0.45f, 0.10f, 0.00f, 1.f },
    { "05 Lead / Dialogue Dry Room",    0.26f, 0.18f, 0.75f, 0.25f, 220.0f, -1.0f, 0.50f, 0.40f, 0.45f,  8.0f, 0.55f, 0.15f, 0.68f, 0.f, 0.55f, 0.22f, 0.32f, 0.00f, 0.00f, 0.f },
    { "06 Choir & Pads Wide Hall",      0.58f, 0.82f, 3.45f, 0.65f, 240.0f, -2.0f, 0.40f, 0.50f, 0.20f, 36.0f, 0.30f, 0.82f, 1.00f, 2.f, 0.75f, 0.75f, 0.78f, 0.12f, 0.28f, 5.f },
    { "07 Vocal Intimate Close",        0.34f, 0.34f, 1.20f, 0.45f, 240.0f, -1.8f, 0.60f, 0.45f, 0.45f, 14.0f, 0.45f, 0.30f, 0.78f, 1.f, 0.62f, 0.28f, 0.40f, 0.08f, 0.00f, 0.f },
    { "08 Vocal Pop / Hybrid Lead",     0.46f, 0.56f, 2.05f, 0.55f, 260.0f, -2.2f, 0.68f, 0.50f, 0.50f, 22.0f, 0.28f, 0.58f, 0.94f, 1.f, 0.65f, 0.50f, 0.58f, 0.18f, 0.08f, 3.f },
    { "09 Vocal Anthem Swell",          0.56f, 0.78f, 3.15f, 0.72f, 240.0f, -1.8f, 0.64f, 0.50f, 0.35f, 32.0f, 0.28f, 0.78f, 1.00f, 2.f, 0.74f, 0.72f, 0.76f, 0.20f, 0.32f, 4.f },
    { "10 Vocal Rhythmic Staccato",     0.40f, 0.32f, 1.10f, 0.40f, 260.0f, -1.5f, 0.58f, 0.50f, 0.55f, 12.0f, 0.40f, 0.24f, 0.80f, 1.f, 0.55f, 0.30f, 0.35f, 0.22f, 0.00f, 1.f }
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
    pEngineMode    = apvts.getRawParameterValue("engineMode");
    pLfDamping     = apvts.getRawParameterValue("lfDamping");
    pRoomDepth     = apvts.getRawParameterValue("roomDepth");
    pBloomDiff     = apvts.getRawParameterValue("bloomDiff");
    pDelayMix      = apvts.getRawParameterValue("delayMix");
    pShimmerAmount = apvts.getRawParameterValue("shimmerAmount");
    pUseIrStage    = apvts.getRawParameterValue("useIrStage");
    pFreeze        = apvts.getRawParameterValue("freeze");
    pDelaySync     = apvts.getRawParameterValue("delaySync");

    slotAState = apvts.copyState();
    slotBState = apvts.copyState();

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
        apvts.getParameter("stereoWidth"),
        apvts.getParameter("engineMode"),
        apvts.getParameter("lfDamping"),
        apvts.getParameter("roomDepth"),
        apvts.getParameter("bloomDiff"),
        apvts.getParameter("delayMix"),
        apvts.getParameter("shimmerAmount"),
        apvts.getParameter("emotionCue")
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
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "preHpfHz",      1 }, "Pre-HPF Hz",      juce::NormalisableRange<float>(40.0f, 800.0f, 1.0f, 0.5f), 200.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "hiShelfDb",     1 }, "High Shelf dB",  -12.0f, 3.0f, -2.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "deEssAmount",   1 }, "De-Ess (6.8kHz)", 0.0f, 1.0f, 0.25f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "deMudAmount",   1 }, "Dynamic De-Mud",  0.0f, 1.0f, 0.50f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "leadDuck",      1 }, "Lead Ducking",    0.0f, 1.0f, 0.25f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "preDelayMs",    1 }, "Pre-Delay ms",    0.0f, 120.0f, 28.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "wetMix",        1 }, "Wet Mix",         0.0f, 1.0f, 0.35f));
    params.push_back(std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "wetBusMode",    1 }, "100% Wet Bus",    false));
    params.push_back(std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass",        1 }, "Bypass",          false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "emotionCue",   1 }, "Emotion Cue",
        juce::StringArray { "Intimate", "Tension", "Warmth", "Lift", "Epic Swell", "Ethereal" }, 2));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "hallDamping",   1 }, "Hall Damping",    0.0f, 0.95f, 0.34f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "hallModDepth",  1 }, "Hall Modulation", 0.0f, 1.0f,  0.68f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "stereoWidth",   1 }, "Stereo Width",    0.0f, 1.0f,  1.00f));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "engineMode",   1 }, "Reverb Engine",
        juce::StringArray { "Hall", "Plate", "Bloom" }, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "lfDamping",     1 }, "LF Decay",        0.30f, 1.00f, 0.72f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "roomDepth",     1 }, "Stage Depth",     0.0f,  1.00f, 0.60f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "bloomDiff",     1 }, "Attack Bloom",    0.20f, 0.85f, 0.65f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "delayMix",      1 }, "Stereo Delay",    0.0f,  1.00f, 0.00f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "shimmerAmount", 1 }, "Shimmer +12st",   0.0f,  1.00f, 0.00f));
    params.push_back(std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "useIrStage",    1 }, "IR Stage Mode",   false));
    params.push_back(std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "freeze",        1 }, "Reverb Freeze",   false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "delaySync",    1 }, "Delay Sync",
        juce::StringArray { "1/16", "1/8", "1/8D", "1/4", "1/4D" }, 2));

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
    const float rawEng = pEngineMode->load(std::memory_order_relaxed);
    p.engineMode    = std::isfinite(rawEng) ? juce::roundToInt(rawEng) : 0;
    p.lfDamping     = pLfDamping->load(std::memory_order_relaxed);
    p.roomDepth     = pRoomDepth->load(std::memory_order_relaxed);
    p.bloomDiff     = pBloomDiff->load(std::memory_order_relaxed);
    p.delayMix      = pDelayMix->load(std::memory_order_relaxed);
    p.shimmerAmount = pShimmerAmount->load(std::memory_order_relaxed);
    p.useIrStage    = pUseIrStage->load(std::memory_order_relaxed) >= 0.5f;
    p.freeze        = pFreeze->load(std::memory_order_relaxed) >= 0.5f;
    const float rawSync = pDelaySync->load(std::memory_order_relaxed);
    p.delaySync     = std::isfinite(rawSync) ? juce::roundToInt(rawSync) : 2;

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
    const std::array<float, 20> vals {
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
        preset.stereoWidth,
        preset.engineMode,
        preset.lfDamping,
        preset.roomDepth,
        preset.bloomDiff,
        preset.delayMix,
        preset.shimmerAmount,
        preset.emotionCue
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

bool SpaceweaveAudioProcessor::loadStageIrFile(const juce::File& file)
{
    const bool ok = dspChain.getConvolutionStage().loadImpulseResponseFile(file);
    if (ok)
    {
        if (auto* param = apvts.getParameter("useIrStage"))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost(1.0f);
            param->endChangeGesture();
        }
    }
    return ok;
}

void SpaceweaveAudioProcessor::clearStageIr()
{
    dspChain.getConvolutionStage().clearImpulseResponse();
    if (auto* param = apvts.getParameter("useIrStage"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(0.0f);
        param->endChangeGesture();
    }
}

void SpaceweaveAudioProcessor::toggleAB()
{
    if (activeSlotB)
    {
        slotBState = apvts.copyState();
        if (slotAState.isValid())
            apvts.replaceState(slotAState.createCopy());
        activeSlotB = false;
    }
    else
    {
        slotAState = apvts.copyState();
        if (slotBState.isValid())
            apvts.replaceState(slotBState.createCopy());
        activeSlotB = true;
    }
}

void SpaceweaveAudioProcessor::copyActiveToOtherSlot()
{
    if (activeSlotB)
        slotAState = apvts.copyState();
    else
        slotBState = apvts.copyState();
}

bool SpaceweaveAudioProcessor::saveUserPreset(const juce::File& file)
{
    auto state = apvts.copyState();
    state.setProperty("activePresetIndex", currentPresetIndex.load(std::memory_order_relaxed), nullptr);
    state.setProperty("stageIrPath", dspChain.getConvolutionStage().getLoadedIrPath(), nullptr);
    timelineEngine.saveToValueTree(state);
    if (auto xml = state.createXml())
        return xml->writeTo(file);
    return false;
}

bool SpaceweaveAudioProcessor::loadUserPreset(const juce::File& file)
{
    if (!file.existsAsFile())
        return false;
    if (auto xml = juce::XmlDocument::parse(file))
    {
        if (xml->hasTagName(apvts.state.getType()))
        {
            pendingHostPresetNotify.store(-1, std::memory_order_release);
            cancelPendingUpdate();
            auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            timelineEngine.loadFromValueTree(tree);
            if (tree.hasProperty("activePresetIndex"))
            {
                const int idx = juce::jlimit(0, static_cast<int>(kFactoryPresets.size()) - 1,
                                             static_cast<int>(tree.getProperty("activePresetIndex")));
                currentPresetIndex.store(idx, std::memory_order_relaxed);
            }
            if (tree.hasProperty("stageIrPath"))
            {
                const juce::String irPath = tree.getProperty("stageIrPath").toString();
                if (irPath.isNotEmpty() && juce::File(irPath).existsAsFile())
                    dspChain.getConvolutionStage().loadImpulseResponseFile(juce::File(irPath));
            }
            return true;
        }
    }
    return false;
}

void SpaceweaveAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("activePresetIndex", currentPresetIndex.load(std::memory_order_relaxed), nullptr);
    state.setProperty("stageIrPath", dspChain.getConvolutionStage().getLoadedIrPath(), nullptr);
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
            if (tree.hasProperty("stageIrPath"))
            {
                const juce::String irPath = tree.getProperty("stageIrPath").toString();
                if (irPath.isNotEmpty())
                {
                    juce::File irFile(irPath);
                    if (irFile.existsAsFile())
                        dspChain.getConvolutionStage().loadImpulseResponseFile(irFile);
                }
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
