#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
struct PresetDef
{
    const char* name;
    const char* roleBadge;
    float stageRoom, roomHall, hallDecay, riderDepth, preHpf, hiShelf, deEss, deMud, leadDuck, preDelay;
    float hallDamping, hallModDepth, stereoWidth, erToHallSend;
};

constexpr std::array<PresetDef, 10> kFactoryPresets {{
    { "01 Strings Legato Hall",         "LONGS",  0.48f, 0.68f, 2.60f, 0.55f, 340.0f, -2.5f, 0.25f, 0.50f, 0.25f, 28.0f, 0.34f, 0.68f, 1.00f, 0.45f },
    { "02 Strings Shorts Ostinato",     "SHORTS", 0.42f, 0.45f, 1.90f, 0.40f, 380.0f, -2.0f, 0.30f, 0.55f, 0.35f, 16.0f, 0.40f, 0.42f, 0.90f, 0.25f },
    { "03 Brass & Winds Stage Hall",    "LONGS",  0.55f, 0.60f, 2.40f, 0.50f, 320.0f, -3.0f, 0.40f, 0.50f, 0.30f, 24.0f, 0.36f, 0.55f, 0.95f, 0.40f },
    { "04 Percussion & Pulses Room",    "PERC",   0.62f, 0.28f, 1.35f, 0.35f, 225.0f, -1.5f, 0.35f, 0.60f, 0.20f, 10.0f, 0.48f, 0.22f, 0.85f, 0.15f },
    { "05 Lead / Dialogue Dry Room",    "DRY",    0.30f, 0.20f, 0.85f, 0.25f, 260.0f, -1.0f, 0.55f, 0.40f, 0.45f,  8.0f, 0.58f, 0.15f, 0.68f, 0.05f },
    { "06 Choir & Pads Wide Hall",      "LONGS",  0.58f, 0.82f, 3.45f, 0.65f, 360.0f, -3.5f, 0.45f, 0.55f, 0.20f, 36.0f, 0.46f, 0.82f, 1.00f, 0.70f },
    { "07 Vocal Intimate Close",        "VOCAL",  0.38f, 0.32f, 1.25f, 0.45f, 280.0f, -2.0f, 0.65f, 0.45f, 0.45f, 14.0f, 0.52f, 0.30f, 0.76f, 0.15f },
    { "08 Vocal Pop / Hybrid Lead",     "VOCAL",  0.46f, 0.54f, 2.05f, 0.55f, 310.0f, -2.5f, 0.72f, 0.50f, 0.50f, 22.0f, 0.30f, 0.58f, 0.94f, 0.30f },
    { "09 Vocal Anthem Swell",          "VOCAL",  0.56f, 0.78f, 3.15f, 0.72f, 340.0f, -3.0f, 0.68f, 0.55f, 0.35f, 32.0f, 0.32f, 0.78f, 1.00f, 0.55f },
    { "10 Vocal Rhythmic Staccato",     "VOCAL",  0.44f, 0.30f, 1.15f, 0.40f, 300.0f, -1.5f, 0.62f, 0.50f, 0.55f, 12.0f, 0.44f, 0.20f, 0.78f, 0.12f }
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
    pErToHallSend  = apvts.getRawParameterValue("erToHallSend");
    pHallLock      = apvts.getRawParameterValue("hallLock");
}

SpaceweaveAudioProcessor::~SpaceweaveAudioProcessor()
{
    aliveFlag->store(false, std::memory_order_release);
}

juce::AudioProcessorValueTreeState::ParameterLayout SpaceweaveAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto stageGroup = std::make_unique<juce::AudioProcessorParameterGroup>("stage", "Stage & Blend", "|");
    stageGroup->addChild(std::make_unique<juce::AudioParameterFloat>("stageRoom",     "Stage Room",    0.0f, 1.0f, 0.48f));
    stageGroup->addChild(std::make_unique<juce::AudioParameterFloat>("roomHallBlend", "Room / Hall",   0.0f, 1.0f, 0.68f));
    stageGroup->addChild(std::make_unique<juce::AudioParameterFloat>("erToHallSend",  "ER -> Hall",    0.0f, 1.0f, 0.35f));

    auto hallGroup = std::make_unique<juce::AudioProcessorParameterGroup>("hall", "Hall Geometry", "|");
    hallGroup->addChild(std::make_unique<juce::AudioParameterFloat>("hallDecay",    "Hall Decay",    juce::NormalisableRange<float>(0.4f, 4.5f, 0.01f, 0.65f), 2.60f));
    hallGroup->addChild(std::make_unique<juce::AudioParameterFloat>("hallDamping",  "Hall Damping",  0.0f, 0.95f, 0.34f));
    hallGroup->addChild(std::make_unique<juce::AudioParameterFloat>("hallModDepth", "Hall Mod",      0.0f, 1.0f,  0.65f));
    hallGroup->addChild(std::make_unique<juce::AudioParameterFloat>("stereoWidth",  "Stereo Width",  0.0f, 1.0f,  1.00f));
    hallGroup->addChild(std::make_unique<juce::AudioParameterBool> ("hallLock",     "Hall Lock",     false));

    auto condGroup = std::make_unique<juce::AudioProcessorParameterGroup>("conditioning", "Pre-Conditioning", "|");
    condGroup->addChild(std::make_unique<juce::AudioParameterFloat>("preHpfHz",    "Pre-HPF",     juce::NormalisableRange<float>(40.0f, 800.0f, 1.0f, 0.5f), 340.0f));
    condGroup->addChild(std::make_unique<juce::AudioParameterFloat>("hiShelfDb",   "Hi-Shelf",    -12.0f, 3.0f, -2.5f));
    condGroup->addChild(std::make_unique<juce::AudioParameterFloat>("deEssAmount", "De-Ess 6.8K", 0.0f, 1.0f, 0.45f));
    condGroup->addChild(std::make_unique<juce::AudioParameterFloat>("preDelayMs",  "Pre-Delay",   0.0f, 120.0f, 24.0f));

    auto cleanGroup = std::make_unique<juce::AudioProcessorParameterGroup>("cleanup", "Tail Dynamics", "|");
    cleanGroup->addChild(std::make_unique<juce::AudioParameterFloat>("deMudAmount", "4B De-Mud", 0.0f, 1.0f, 0.50f));
    cleanGroup->addChild(std::make_unique<juce::AudioParameterFloat>("leadDuck",    "Lead Duck", 0.0f, 1.0f, 0.30f));

    auto riderGroup = std::make_unique<juce::AudioProcessorParameterGroup>("rider", "Emotion Rider", "|");
    riderGroup->addChild(std::make_unique<juce::AudioParameterFloat>("riderDepth", "Rider Depth", 0.0f, 1.0f, 0.55f));
    riderGroup->addChild(std::make_unique<juce::AudioParameterChoice>("emotionCue", "Emotion Cue",
        juce::StringArray { "Intimate", "Tension", "Warmth", "Lift", "Epic Swell", "Ethereal" }, 2));

    auto routeGroup = std::make_unique<juce::AudioProcessorParameterGroup>("routing", "Output & Bus", "|");
    routeGroup->addChild(std::make_unique<juce::AudioParameterBool> ("wetBusMode", "100% Wet Bus", true));
    routeGroup->addChild(std::make_unique<juce::AudioParameterFloat>("wetMix",     "Insert Mix",   0.0f, 1.0f, 0.35f));
    routeGroup->addChild(std::make_unique<juce::AudioParameterBool> ("bypass",     "Bypass",       false));

    layout.add(std::move(stageGroup));
    layout.add(std::move(hallGroup));
    layout.add(std::move(condGroup));
    layout.add(std::move(cleanGroup));
    layout.add(std::move(riderGroup));
    layout.add(std::move(routeGroup));
    return layout;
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
    p.emotionCue    = static_cast<int>(pEmotionCue->load(std::memory_order_relaxed));
    p.hallDamping   = pHallDamping->load(std::memory_order_relaxed);
    p.hallModDepth  = pHallModDepth->load(std::memory_order_relaxed);
    p.stereoWidth   = pStereoWidth->load(std::memory_order_relaxed);
    p.erToHallSend  = pErToHallSend->load(std::memory_order_relaxed);

    dspChain.processBlock(buffer, p, timelineEngine, telemetry);
}

void SpaceweaveAudioProcessor::applyPresetOnMessageThread(int index)
{
    const auto& preset = kFactoryPresets[static_cast<size_t>(index)];
    auto setParam = [&](const char* id, float val)
    {
        if (auto* param = apvts.getParameter(id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->convertTo0to1(val));
            param->endChangeGesture();
        }
    };

    const bool isHallLocked = (pHallLock != nullptr) && (pHallLock->load(std::memory_order_relaxed) >= 0.5f);

    setParam("stageRoom",     preset.stageRoom);
    setParam("roomHallBlend", preset.roomHall);
    setParam("erToHallSend",  preset.erToHallSend);
    if (!isHallLocked)
    {
        setParam("hallDecay",    preset.hallDecay);
        setParam("hallDamping",  preset.hallDamping);
        setParam("hallModDepth", preset.hallModDepth);
        setParam("stereoWidth",  preset.stereoWidth);
    }
    setParam("riderDepth",    preset.riderDepth);
    setParam("preHpfHz",      preset.preHpf);
    setParam("hiShelfDb",     preset.hiShelf);
    setParam("deEssAmount",   preset.deEss);
    setParam("preDelayMs",    preset.preDelay);
    setParam("deMudAmount",   preset.deMud);
    setParam("leadDuck",      preset.leadDuck);
}

void SpaceweaveAudioProcessor::setCurrentProgram(int index)
{
    const int clamped = juce::jlimit(0, static_cast<int>(kFactoryPresets.size()) - 1, index);
    currentPresetIndex.store(clamped, std::memory_order_relaxed);

    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        applyPresetOnMessageThread(clamped);
    }
    else
    {
        auto flag = aliveFlag;
        juce::MessageManager::callAsync([this, flag, clamped]
        {
            if (flag->load(std::memory_order_acquire))
                applyPresetOnMessageThread(clamped);
        });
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
            auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            timelineEngine.loadFromValueTree(tree);
            if (tree.hasProperty("activePresetIndex"))
                currentPresetIndex.store(static_cast<int>(tree.getProperty("activePresetIndex")), std::memory_order_relaxed);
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
