#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
constexpr float kBaseWidth  = 1140.0f;
constexpr float kBaseHeight = 680.0f;

struct PresetBadgeInfo
{
    const char* name;
    const char* badge;
};

constexpr std::array<PresetBadgeInfo, 10> kPresetBadges {{
    { "01 Strings Legato Hall",         "LONGS"  },
    { "02 Strings Shorts Ostinato",     "SHORTS" },
    { "03 Brass & Winds Stage Hall",    "LONGS"  },
    { "04 Percussion & Pulses Room",    "PERC"   },
    { "05 Lead / Dialogue Dry Room",    "DRY"    },
    { "06 Choir & Pads Wide Hall",      "LONGS"  },
    { "07 Vocal Intimate Close",        "VOCAL"  },
    { "08 Vocal Pop / Hybrid Lead",     "VOCAL"  },
    { "09 Vocal Anthem Swell",          "VOCAL"  },
    { "10 Vocal Rhythmic Staccato",     "VOCAL"  }
}};
} // namespace

SpaceweaveLookAndFeel::SpaceweaveLookAndFeel()
{
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF282826));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFF3E3B34));
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFDAD6CC));
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xFFF5B942));
    setColour(juce::ToggleButton::textColourId, juce::Colour(0xFF1E1E1C));
}

void SpaceweaveLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPos, float rotaryStartAngle,
                                             float rotaryEndAngle, juce::Slider& slider)
{
    const float radius = static_cast<float>(juce::jmin(width, height)) * 0.35f;
    const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    const bool isGold = slider.getProperties().getWithDefault("goldAccent", false);
    const juce::Colour accent = isGold ? juce::Colour(0xFFF5B942) : juce::Colour(0xFF56CCF2);

    constexpr int kNumTicks = 21;
    for (int t = 0; t < kNumTicks; ++t)
    {
        const float frac = static_cast<float>(t) / static_cast<float>(kNumTicks - 1);
        const float tickAngle = rotaryStartAngle + frac * (rotaryEndAngle - rotaryStartAngle);
        const bool isMajor = (t % 5 == 0) || (t == kNumTicks / 2);
        const bool isLit = frac <= sliderPos + 0.005f;

        const float rInner = radius + 3.5f;
        const float rOuter = radius + (isMajor ? 9.5f : 6.8f);
        const float sinA = std::sin(tickAngle);
        const float cosA = std::cos(tickAngle);

        g.setColour(isLit ? accent : juce::Colour(0xFFE6E3DC).withAlpha(isMajor ? 0.75f : 0.38f));
        g.drawLine(cx + rInner * sinA, cy - rInner * cosA,
                   cx + rOuter * sinA, cy - rOuter * cosA,
                   isMajor ? 1.5f : 1.0f);
    }

    const float collarR = radius * 1.05f;
    g.setColour(juce::Colour(0xFF141413));
    g.fillEllipse(cx - collarR, cy - collarR, collarR * 2.0f, collarR * 2.0f);

    const float capR = radius * 0.85f;
    juce::ColourGradient silverGrad(juce::Colour(0xFFE8E4DC), cx - capR * 0.55f, cy - capR * 0.55f,
                                    juce::Colour(0xFF8C8982), cx + capR * 0.60f, cy + capR * 0.60f, false);
    silverGrad.addColour(0.45, juce::Colour(0xFFC3BFB7));
    g.setGradientFill(silverGrad);
    g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

    g.setColour(juce::Colours::white.withAlpha(0.55f));
    g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.1f);

    juce::Path pointer;
    pointer.addRoundedRectangle(-1.5f, -capR + 2.0f, 3.0f, capR * 0.56f, 1.3f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
    g.setColour(juce::Colour(0xFF1B1B19));
    g.fillPath(pointer);
}

LevelingCurveModalComponent::LevelingCurveModalComponent(SpaceweaveAudioProcessor& proc,
                                                         std::function<void()> onCloseCallback)
    : processor(proc), onClose(std::move(onCloseCallback))
{
    setWantsKeyboardFocus(true);

    addAndMakeVisible(modeLiveBtn);
    addAndMakeVisible(modeReadBtn);
    addAndMakeVisible(barsBtn);
    addAndMakeVisible(smoothBtn);
    addAndMakeVisible(clearBtn);
    addAndMakeVisible(closeBtn);

    modeLiveBtn.onClick = [this] { processor.getTimelineEngine().setMode(TimelineCurveEngine::Mode::LiveWrite); repaint(); };
    modeReadBtn.onClick = [this] { processor.getTimelineEngine().setMode(TimelineCurveEngine::Mode::ReadEdit); repaint(); };
    barsBtn.onClick = [this]
    {
        auto& tl = processor.getTimelineEngine();
        const int nextBars = (tl.getSongBars() == 8) ? 16 : 8;
        tl.setSongBars(nextBars);
        barsBtn.setButtonText(nextBars == 8 ? "8 BARS" : "16 BARS");
        repaint();
    };
    smoothBtn.onClick = [this] { smoothCurveBins(); };
    clearBtn.onClick  = [this] { clearCurveBins(); };
    closeBtn.onClick  = [this] { if (onClose) onClose(); };

    startTimerHz(30);
}

LevelingCurveModalComponent::~LevelingCurveModalComponent() { stopTimer(); }
void LevelingCurveModalComponent::timerCallback() { repaint(); }

juce::Rectangle<float> LevelingCurveModalComponent::getPlotBounds() const
{
    auto area = getLocalBounds().toFloat().reduced(24.0f);
    area.removeFromTop(58.0f);
    area.removeFromBottom(24.0f);
    return area;
}

void LevelingCurveModalComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xE80A0C0F));

    auto modalRect = getLocalBounds().toFloat().reduced(14.0f);
    g.setColour(juce::Colour(0xFF14171A));
    g.fillRoundedRectangle(modalRect, 10.0f);
    g.setColour(juce::Colour(0xFFD6D2C9).withAlpha(0.55f));
    g.drawRoundedRectangle(modalRect, 10.0f, 1.5f);

    const auto& tl = processor.getTimelineEngine();
    const int totalBars = tl.getSongBars();
    const double ppq = std::max(0.0, tl.getCurrentPpq());
    const double qPerBar = tl.getQuartersPerBar();
    const double beatUnitQ = 4.0 / static_cast<double>(std::max(1, tl.getTimeSigDenominator()));
    const int currentBar  = static_cast<int>(std::floor(ppq / qPerBar)) % totalBars + 1;
    const int currentBeat = static_cast<int>(std::floor(std::fmod(ppq, qPerBar) / beatUnitQ)) + 1;

    g.setColour(juce::Colour(0xFFF0EDE6));
    g.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    g.drawText("LEVELING HISTORY & CURVE EDITOR (DAW TIMELINE SYNC)",
               modalRect.getX() + 16.0f, modalRect.getY() + 14.0f, 400.0f, 22.0f, juce::Justification::left);

    g.setColour(juce::Colour(0xFFF5B942));
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.drawText(juce::String::formatted("BAR %02d.%d (%d/%d)  |  %.1f BPM  |  %s",
                                       currentBar, currentBeat, tl.getTimeSigNumerator(), tl.getTimeSigDenominator(), tl.getCurrentBpm(),
                                       tl.getMode() == TimelineCurveEngine::Mode::LiveWrite ? "LIVE WRITE" : "READ / EDIT"),
               modalRect.getX() + 16.0f, modalRect.getY() + 34.0f, 360.0f, 18.0f, juce::Justification::left);

    const auto plot = getPlotBounds();
    g.setColour(juce::Colour(0xFF111417));
    g.fillRoundedRectangle(plot, 6.0f);

    auto dbToY = [&](float db) -> float
    {
        const float norm = (juce::jlimit(-12.0f, 9.0f, db) + 12.0f) / 21.0f;
        return plot.getBottom() - norm * plot.getHeight();
    };

    const float dbTicks[] = { 9.0f, 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -9.0f, -12.0f };
    g.setFont(juce::FontOptions(10.5f));
    for (float tickDb : dbTicks)
    {
        const float y = dbToY(tickDb);
        const bool isZero = std::abs(tickDb) < 0.001f;
        g.setColour(isZero ? juce::Colour(0xFFF5B942).withAlpha(0.55f) : juce::Colours::white.withAlpha(0.08f));
        g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
        g.setColour(isZero ? juce::Colour(0xFFF5B942) : juce::Colour(0xFFD2CEC4));
        g.drawText((tickDb > 0.0f ? "+" : "") + juce::String(tickDb, 0) + " dB",
                   plot.getX() + 6.0f, y - 9.0f, 48.0f, 18.0f, juce::Justification::left);
    }

    for (int bar = 0; bar < totalBars; ++bar)
    {
        const float x = plot.getX() + (static_cast<float>(bar) / static_cast<float>(totalBars)) * plot.getWidth();
        g.setColour(juce::Colour(0xFF56CCF2).withAlpha(0.18f));
        g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
        g.setColour(juce::Colour(0xFFD2CEC4));
        g.drawText("BAR " + juce::String(bar + 1), x + 4.0f, plot.getY() + 4.0f, 52.0f, 16.0f, juce::Justification::left);
    }

    juce::Path curvePath, fillPath;
    const float zeroY = dbToY(0.0f);
    for (int i = 0; i < TimelineCurveEngine::kTotalBins; ++i)
    {
        const float x = plot.getX() + (static_cast<float>(i) / static_cast<float>(TimelineCurveEngine::kTotalBins - 1)) * plot.getWidth();
        const float y = dbToY(tl.getBinDb(i));
        if (i == 0)
        {
            curvePath.startNewSubPath(x, y);
            fillPath.startNewSubPath(x, zeroY);
            fillPath.lineTo(x, y);
        }
        else
        {
            curvePath.lineTo(x, y);
            fillPath.lineTo(x, y);
        }
    }
    fillPath.lineTo(plot.getRight(), zeroY);
    fillPath.closeSubPath();

    const bool isRead = (tl.getMode() == TimelineCurveEngine::Mode::ReadEdit);
    const juce::Colour lineCol = isRead ? juce::Colour(0xFFF5B942) : juce::Colour(0xFF56CCF2);
    g.setColour(lineCol.withAlpha(0.18f));
    g.fillPath(fillPath);
    g.setColour(lineCol);
    g.strokePath(curvePath, juce::PathStrokeType(2.5f));

    const float playNorm = static_cast<float>(tl.getCurrentBin()) / static_cast<float>(TimelineCurveEngine::kTotalBins);
    const float headX = plot.getX() + juce::jlimit(0.0f, 1.0f, playNorm) * plot.getWidth();
    g.setColour(juce::Colour(0xFFF5B942));
    g.drawVerticalLine(juce::roundToInt(headX), plot.getY(), plot.getBottom());
}

void LevelingCurveModalComponent::resized()
{
    auto modalRect = getLocalBounds().toFloat().reduced(14.0f);
    auto topBar = modalRect.removeFromTop(46.0f).reduced(12.0f, 8.0f);

    closeBtn.setBounds(topBar.removeFromRight(140.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    clearBtn.setBounds(topBar.removeFromRight(92.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    smoothBtn.setBounds(topBar.removeFromRight(80.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    barsBtn.setBounds(topBar.removeFromRight(76.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    modeReadBtn.setBounds(topBar.removeFromRight(94.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    modeLiveBtn.setBounds(topBar.removeFromRight(94.0f).toNearestInt());
}

void LevelingCurveModalComponent::sculptAtPoint(juce::Point<float> pt, bool isNewStroke)
{
    const auto plot = getPlotBounds();
    if (!plot.contains(pt))
        return;

    auto& tl = processor.getTimelineEngine();
    tl.setMode(TimelineCurveEngine::Mode::ReadEdit);

    const float normX = juce::jlimit(0.0f, 1.0f, (pt.x - plot.getX()) / plot.getWidth());
    const float normY = juce::jlimit(0.0f, 1.0f, (plot.getBottom() - pt.y) / plot.getHeight());
    const int bin = juce::jlimit(0, TimelineCurveEngine::kTotalBins - 1,
                                 static_cast<int>(std::round(normX * static_cast<float>(TimelineCurveEngine::kTotalBins - 1))));
    const float db = -12.0f + normY * 21.0f;

    if (isNewStroke || lastSculptBin < 0)
    {
        tl.setBinDb(bin, db);
    }
    else
    {
        const int startBin = std::min(lastSculptBin, bin);
        const int endBin   = std::max(lastSculptBin, bin);
        const float startDb = (startBin == bin) ? db : lastSculptDb;
        const float endDb   = (startBin == bin) ? lastSculptDb : db;
        for (int i = startBin; i <= endBin; ++i)
        {
            const float t = (endBin > startBin) ? static_cast<float>(i - startBin) / static_cast<float>(endBin - startBin) : 1.0f;
            tl.setBinDb(i, startDb + t * (endDb - startDb));
        }
    }

    lastSculptBin = bin;
    lastSculptDb = db;
    repaint();
}

void LevelingCurveModalComponent::mouseDown(const juce::MouseEvent& e) { sculptAtPoint(e.position, true); }
void LevelingCurveModalComponent::mouseDrag(const juce::MouseEvent& e) { sculptAtPoint(e.position, false); }
void LevelingCurveModalComponent::mouseUp(const juce::MouseEvent&)     { lastSculptBin = -1; }

bool LevelingCurveModalComponent::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onClose) onClose();
        return true;
    }
    return false;
}

void LevelingCurveModalComponent::smoothCurveBins()
{
    auto& tl = processor.getTimelineEngine();
    std::array<float, TimelineCurveEngine::kTotalBins> copy {};
    for (int i = 0; i < TimelineCurveEngine::kTotalBins; ++i)
        copy[static_cast<size_t>(i)] = tl.getBinDb(i);
    for (int i = 1; i < TimelineCurveEngine::kTotalBins - 1; ++i)
    {
        tl.setBinDb(i, 0.25f * copy[static_cast<size_t>(i - 1)]
                     + 0.50f * copy[static_cast<size_t>(i)]
                     + 0.25f * copy[static_cast<size_t>(i + 1)]);
    }
    repaint();
}

void LevelingCurveModalComponent::clearCurveBins()
{
    auto& tl = processor.getTimelineEngine();
    for (int i = 0; i < TimelineCurveEngine::kTotalBins; ++i)
        tl.setBinDb(i, 0.0f);
    repaint();
}

SpaceweaveAudioProcessorEditor::SpaceweaveAudioProcessorEditor(SpaceweaveAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setLookAndFeel(&lnf);

    setResizable(true, true);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio(static_cast<double>(kBaseWidth) / static_cast<double>(kBaseHeight));
    setResizeLimits(880, 505, 1728, 992);
    setSize(static_cast<int>(kBaseWidth), static_cast<int>(kBaseHeight));

    auto& apvts = processor.getApvts();

    configureKnob(stageRoomSlider,  stageRoomLabel,  "STAGE ROOM",  false);
    configureKnob(roomHallSlider,   roomHallLabel,   "ROOM / HALL", false);
    configureKnob(hallDecaySlider,  hallDecayLabel,  "HALL DECAY",  true);
    configureKnob(riderDepthSlider, riderDepthLabel, "RIDER DEPTH", true);

    configureKnob(preHpfSlider,   preHpfLabel,   "PRE-HPF",   false);
    configureKnob(hiShelfSlider,  hiShelfLabel,  "HI-SHELF",  false);
    configureKnob(deEssSlider,    deEssLabel,    "DE-ESS",    true);
    configureKnob(preDelaySlider, preDelayLabel, "PRE-DELAY", false);

    configureKnob(hallDampSlider,    hallDampLabel,    "DAMPING", true);
    configureKnob(hallModSlider,     hallModLabel,     "MOD",     true);
    configureKnob(stereoWidthSlider, stereoWidthLabel, "WIDTH",   false);

    configureKnob(deMudSlider,    deMudLabel,    "4B DE-MUD",  false);
    configureKnob(leadDuckSlider, leadDuckLabel, "LEAD DUCK",  true);
    configureKnob(wetMixSlider,   wetMixLabel,   "INSERT MIX", false);
    configureKnob(erToHallSlider, erToHallLabel, "ER -> HALL", false);

    stageRoomAtt  = std::make_unique<SliderAttachment>(apvts, "stageRoom",     stageRoomSlider);
    roomHallAtt   = std::make_unique<SliderAttachment>(apvts, "roomHallBlend", roomHallSlider);
    hallDecayAtt  = std::make_unique<SliderAttachment>(apvts, "hallDecay",     hallDecaySlider);
    riderDepthAtt = std::make_unique<SliderAttachment>(apvts, "riderDepth",    riderDepthSlider);

    preHpfAtt   = std::make_unique<SliderAttachment>(apvts, "preHpfHz",    preHpfSlider);
    hiShelfAtt  = std::make_unique<SliderAttachment>(apvts, "hiShelfDb",   hiShelfSlider);
    deEssAtt    = std::make_unique<SliderAttachment>(apvts, "deEssAmount", deEssSlider);
    preDelayAtt = std::make_unique<SliderAttachment>(apvts, "preDelayMs",  preDelaySlider);

    hallDampAtt    = std::make_unique<SliderAttachment>(apvts, "hallDamping",  hallDampSlider);
    hallModAtt     = std::make_unique<SliderAttachment>(apvts, "hallModDepth", hallModSlider);
    stereoWidthAtt = std::make_unique<SliderAttachment>(apvts, "stereoWidth",  stereoWidthSlider);

    deMudAtt    = std::make_unique<SliderAttachment>(apvts, "deMudAmount",  deMudSlider);
    leadDuckAtt = std::make_unique<SliderAttachment>(apvts, "leadDuck",     leadDuckSlider);
    wetMixAtt   = std::make_unique<SliderAttachment>(apvts, "wetMix",       wetMixSlider);
    erToHallAtt = std::make_unique<SliderAttachment>(apvts, "erToHallSend", erToHallSlider);

    for (size_t i = 0; i < emotionCueBtns.size(); ++i)
    {
        emotionCueBtns[i].setClickingTogglesState(false);
        emotionCueBtns[i].onClick = [this, idx = static_cast<int>(i)] { selectEmotionCue(idx); };
        addAndMakeVisible(emotionCueBtns[i]);
    }

    vpStageBtn.onClick = [this] { setViewportMode(ViewportMode::Stage); };
    vpEqMudBtn.onClick = [this] { setViewportMode(ViewportMode::EqMud); };
    vpRiderBtn.onClick = [this] { setViewportMode(ViewportMode::Rider); };
    addAndMakeVisible(vpStageBtn);
    addAndMakeVisible(vpEqMudBtn);
    addAndMakeVisible(vpRiderBtn);

    addAndMakeVisible(prevPresetBtn);
    addAndMakeVisible(nextPresetBtn);
    addAndMakeVisible(hallLockBtn);
    addAndMakeVisible(wetBusBtn);
    addAndMakeVisible(bypassBtn);
    addAndMakeVisible(openGraphBtn);

    hallLockAtt = std::make_unique<ButtonAttachment>(apvts, "hallLock",   hallLockBtn);
    wetBusAtt   = std::make_unique<ButtonAttachment>(apvts, "wetBusMode", wetBusBtn);
    bypassAtt   = std::make_unique<ButtonAttachment>(apvts, "bypass",     bypassBtn);

    prevPresetBtn.onClick = [this] { selectPreset((activePresetIndex + 9) % 10); };
    nextPresetBtn.onClick = [this] { selectPreset((activePresetIndex + 1) % 10); };
    openGraphBtn.onClick  = [this] { openGraphModal(); };

    activePresetIndex = processor.getCurrentProgram();
    currentCutawayImage = getCutawayImageForPreset(activePresetIndex);
    setViewportMode(ViewportMode::Stage);
    updateControlOwnershipStates();
    startTimerHz(30);
}

SpaceweaveAudioProcessorEditor::~SpaceweaveAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void SpaceweaveAudioProcessorEditor::configureKnob(juce::Slider& slider, juce::Label& label,
                                                   const juce::String& title, bool goldAccent)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 15);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xFFEDEAE4));
    slider.getProperties().set("goldAccent", goldAccent);
    addAndMakeVisible(slider);

    label.setText(title, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setFont(juce::FontOptions(9.8f, juce::Font::bold));
    label.setColour(juce::Label::textColourId, juce::Colour(0xFFE6E3DC));
    addAndMakeVisible(label);
}

void SpaceweaveAudioProcessorEditor::setViewportMode(ViewportMode mode)
{
    viewportMode = mode;
    vpStageBtn.setToggleState(mode == ViewportMode::Stage, juce::dontSendNotification);
    vpEqMudBtn.setToggleState(mode == ViewportMode::EqMud, juce::dontSendNotification);
    vpRiderBtn.setToggleState(mode == ViewportMode::Rider, juce::dontSendNotification);
    repaint();
}

void SpaceweaveAudioProcessorEditor::updateControlOwnershipStates()
{
    int activeCue = 2;
    if (auto* raw = processor.getApvts().getRawParameterValue("emotionCue"))
        activeCue = juce::jlimit(0, 5, static_cast<int>(raw->load(std::memory_order_relaxed)));

    const bool isCurveOverride = (processor.getTimelineEngine().getMode() == TimelineCurveEngine::Mode::ReadEdit);
    for (size_t i = 0; i < emotionCueBtns.size(); ++i)
    {
        emotionCueBtns[i].setToggleState(!isCurveOverride && static_cast<int>(i) == activeCue, juce::dontSendNotification);
        emotionCueBtns[i].setAlpha(isCurveOverride ? 0.45f : 1.0f);
    }

    const bool wetBusOn = wetBusBtn.getToggleState();
    wetMixSlider.setEnabled(!wetBusOn);
    wetMixSlider.setAlpha(wetBusOn ? 0.40f : 1.0f);
    wetMixLabel.setAlpha(wetBusOn ? 0.45f : 1.0f);
}

void SpaceweaveAudioProcessorEditor::timerCallback()
{
    bool needsRepaint = false;
    if (cutawayCrossfade < 1.0f)
    {
        cutawayCrossfade = std::min(1.0f, cutawayCrossfade + 0.22f);
        needsRepaint = true;
    }

    int activeCue = 2;
    if (auto* raw = processor.getApvts().getRawParameterValue("emotionCue"))
        activeCue = juce::jlimit(0, 5, static_cast<int>(raw->load(std::memory_order_relaxed)));

    const auto& t = processor.getTelemetry();
    const float inDb  = t.inputDb.load(std::memory_order_relaxed);
    const float outDb = std::max(t.outLeftDb.load(std::memory_order_relaxed),
                                 t.outRightDb.load(std::memory_order_relaxed));

    if (activeCue != lastRenderedCue
        || activePresetIndex != lastRenderedPreset
        || std::abs(inDb - lastRenderedInDb) > 0.15f
        || std::abs(outDb - lastRenderedOutDb) > 0.15f
        || viewportMode != ViewportMode::Stage)
    {
        lastRenderedCue = activeCue;
        lastRenderedPreset = activePresetIndex;
        lastRenderedInDb = inDb;
        lastRenderedOutDb = outDb;
        updateControlOwnershipStates();
        needsRepaint = true;
    }

    if (needsRepaint)
        repaint();
}

void SpaceweaveAudioProcessorEditor::selectPreset(int newIndex)
{
    const int clamped = juce::jlimit(0, 9, newIndex);
    if (clamped != activePresetIndex && currentCutawayImage.isValid())
    {
        previousCutawayImage = currentCutawayImage;
        cutawayCrossfade = 0.0f;
    }
    activePresetIndex = clamped;
    processor.setCurrentProgram(activePresetIndex);
    currentCutawayImage = getCutawayImageForPreset(activePresetIndex);
    updateControlOwnershipStates();
    repaint();
}

void SpaceweaveAudioProcessorEditor::selectEmotionCue(int cueIndex)
{
    if (processor.getTimelineEngine().getMode() == TimelineCurveEngine::Mode::ReadEdit)
        processor.getTimelineEngine().setMode(TimelineCurveEngine::Mode::LiveWrite);

    if (auto* param = processor.getApvts().getParameter("emotionCue"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(juce::jlimit(0, 5, cueIndex))));
        param->endChangeGesture();
    }
    updateControlOwnershipStates();
    repaint();
}

juce::Image SpaceweaveAudioProcessorEditor::getCutawayImageForPreset(int index) const
{
    switch (index)
    {
        case 0:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_01_strings_legato_hall_jpg, BinaryData::cutaway_01_strings_legato_hall_jpgSize);
        case 1:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_02_strings_shorts_ostinato_jpg, BinaryData::cutaway_02_strings_shorts_ostinato_jpgSize);
        case 2:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_03_brass_winds_stage_hall_jpg, BinaryData::cutaway_03_brass_winds_stage_hall_jpgSize);
        case 3:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_04_percussion_pulses_tight_room_jpg, BinaryData::cutaway_04_percussion_pulses_tight_room_jpgSize);
        case 4:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_05_lead_dialogue_comedy_dry_room_jpg, BinaryData::cutaway_05_lead_dialogue_comedy_dry_room_jpgSize);
        case 5:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_06_choir_pads_wide_hall_jpg, BinaryData::cutaway_06_choir_pads_wide_hall_jpgSize);
        case 6:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_07_vocal_intimate_close_jpg, BinaryData::cutaway_07_vocal_intimate_close_jpgSize);
        case 7:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_08_vocal_pop_hybrid_lead_jpg, BinaryData::cutaway_08_vocal_pop_hybrid_lead_jpgSize);
        case 8:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_09_vocal_anthem_emotional_swell_jpg, BinaryData::cutaway_09_vocal_anthem_emotional_swell_jpgSize);
        case 9:  return juce::ImageCache::getFromMemory(BinaryData::cutaway_10_vocal_rhythmic_staccato_jpg, BinaryData::cutaway_10_vocal_rhythmic_staccato_jpgSize);
        default: return {};
    }
}

void SpaceweaveAudioProcessorEditor::openGraphModal()
{
    if (graphModal == nullptr)
    {
        graphModal = std::make_unique<LevelingCurveModalComponent>(processor, [this] { closeGraphModal(); });
        addAndMakeVisible(*graphModal);
        graphModal->setBounds(getLocalBounds());
        graphModal->grabKeyboardFocus();
    }
}

void SpaceweaveAudioProcessorEditor::closeGraphModal()
{
    graphModal.reset();
    updateControlOwnershipStates();
    openGraphBtn.grabKeyboardFocus();
    repaint();
}

void SpaceweaveAudioProcessorEditor::drawLedMeter(juce::Graphics& g, juce::Rectangle<float> bounds,
                                                  float db, const juce::String& caption)
{
    g.setColour(juce::Colour(0xFF111417));
    g.fillRoundedRectangle(bounds, 3.0f);

    const int segments = 18;
    const float norm = juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 48.0f);
    const int litCount = static_cast<int>(std::round(norm * static_cast<float>(segments)));
    const float segH = (bounds.getHeight() - 18.0f) / static_cast<float>(segments);

    for (int s = 0; s < segments; ++s)
    {
        const float y = bounds.getBottom() - 16.0f - static_cast<float>(s + 1) * segH;
        const bool lit = s < litCount;
        juce::Colour col = (s >= 15) ? juce::Colour(0xFFF5B942)
                         : (s >= 12) ? juce::Colour(0xFF34D399)
                                     : juce::Colour(0xFF56CCF2);
        g.setColour(lit ? col : col.withAlpha(0.12f));
        g.fillRoundedRectangle(bounds.getX() + 3.0f, y + 1.0f, bounds.getWidth() - 6.0f, segH - 2.0f, 1.5f);
    }

    g.setColour(juce::Colour(0xFFD2CEC4));
    g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    g.drawText(caption, bounds.getX(), bounds.getBottom() - 14.0f, bounds.getWidth(), 13.0f, juce::Justification::centred);
}

void SpaceweaveAudioProcessorEditor::drawViewportOverlay(juce::Graphics& g, juce::Rectangle<float> viewport,
                                                       float sx, float sy)
{
    const auto& t = processor.getTelemetry();
    if (viewportMode == ViewportMode::EqMud)
    {
        g.setColour(juce::Colour(0xCC0D1014));
        g.fillRoundedRectangle(viewport.reduced(12.0f * sx, 44.0f * sy), 5.0f);
        g.setColour(juce::Colour(0xFF56CCF2));
        g.setFont(juce::FontOptions(11.0f * sy, juce::Font::bold));
        g.drawText("CONDITIONING & 4-BAND PARALLEL DE-MUD (220 / 480 / 1800 / 5200 Hz)",
                   viewport.getX() + 20.0f * sx, viewport.getY() + 50.0f * sy, 520.0f * sx, 18.0f * sy, juce::Justification::left);

        const float mudAmps[] = {
            t.deMudGrDb[0].load(std::memory_order_relaxed),
            t.deMudGrDb[1].load(std::memory_order_relaxed),
            t.deMudGrDb[2].load(std::memory_order_relaxed),
            t.deMudGrDb[3].load(std::memory_order_relaxed)
        };
        const char* mudNames[] = { "220 Hz", "480 Hz", "1.8 kHz", "5.2 kHz" };
        for (int b = 0; b < 4; ++b)
        {
            const float bx = viewport.getX() + (36.0f + b * 145.0f) * sx;
            const float by = viewport.getY() + 92.0f * sy;
            const float bw = 112.0f * sx;
            const float bh = 135.0f * sy;
            g.setColour(juce::Colour(0xFF1A1E24));
            g.fillRoundedRectangle(bx, by, bw, bh, 5.0f);
            const float cutNorm = juce::jlimit(0.0f, 1.0f, std::abs(mudAmps[b]) / 3.0f);
            g.setColour(juce::Colour(0xFFF5B942));
            g.fillRoundedRectangle(bx + 12.0f * sx, by + 28.0f * sy, (bw - 24.0f * sx) * cutNorm, 12.0f * sy, 3.0f);
            g.setColour(juce::Colour(0xFFE6E3DC));
            g.drawText(mudNames[b], bx, by + 6.0f * sy, bw, 16.0f * sy, juce::Justification::centred);
            g.drawText(juce::String(mudAmps[b], 1) + " dB", bx, by + 48.0f * sy, bw, 18.0f * sy, juce::Justification::centred);
        }
    }
    else if (viewportMode == ViewportMode::Rider)
    {
        const auto& tl = processor.getTimelineEngine();
        const auto plot = viewport.reduced(18.0f * sx, 46.0f * sy);
        g.setColour(juce::Colour(0xD80D1014));
        g.fillRoundedRectangle(plot, 5.0f);

        juce::Path p;
        for (int i = 0; i < TimelineCurveEngine::kTotalBins; ++i)
        {
            const float normX = static_cast<float>(i) / static_cast<float>(TimelineCurveEngine::kTotalBins - 1);
            const float normY = (juce::jlimit(-12.0f, 9.0f, tl.getBinDb(i)) + 12.0f) / 21.0f;
            const float px = plot.getX() + normX * plot.getWidth();
            const float py = plot.getBottom() - normY * plot.getHeight();
            if (i == 0) p.startNewSubPath(px, py); else p.lineTo(px, py);
        }
        g.setColour(juce::Colour(0xFFF5B942));
        g.strokePath(p, juce::PathStrokeType(2.2f));
    }
}

void SpaceweaveAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float sx = static_cast<float>(getWidth()) / kBaseWidth;
    const float sy = static_cast<float>(getHeight()) / kBaseHeight;
    auto S = [&](float x, float y, float w, float h) -> juce::Rectangle<float>
    {
        return { x * sx, y * sy, w * sx, h * sy };
    };

    juce::ColourGradient bg(juce::Colour(0xFF3E3D3A), 0.0f, 0.0f,
                            juce::Colour(0xFF2B2A28), 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(bg);
    g.fillAll();

    const float headerH = 54.0f * sy;
    juce::ColourGradient topRail(juce::Colour(0xFFDEDAD1), 0.0f, 0.0f,
                                 juce::Colour(0xFFB5B1A8), 0.0f, headerH, false);
    g.setGradientFill(topRail);
    g.fillRect(0.0f, 0.0f, static_cast<float>(getWidth()), headerH);
    g.setColour(juce::Colour(0xFF161614));
    g.fillRect(0.0f, headerH - 2.0f, static_cast<float>(getWidth()), 2.0f);

    g.setColour(juce::Colour(0xFF1A1A18));
    g.setFont(juce::FontOptions(17.5f * sy, juce::Font::bold));
    g.drawText("SPACEWEAVE", S(20, 9, 160, 22), juce::Justification::left);

    g.setColour(juce::Colour(0xFF3A3935));
    g.setFont(juce::FontOptions(9.5f * sy, juce::Font::bold));
    g.drawText("SCORING STAGE + HALL // EMOTION RIDER", S(20, 30, 280, 16), juce::Justification::left);

    const auto& pInfo = kPresetBadges[static_cast<size_t>(juce::jlimit(0, 9, activePresetIndex))];
    g.setColour(juce::Colour(0xFF1C1C1A));
    g.setFont(juce::FontOptions(11.5f * sy, juce::Font::bold));
    g.drawText(pInfo.name, S(346, 14, 215, 26), juce::Justification::centred);

    g.setColour(juce::Colour(0xFF1D1D1B));
    g.fillRoundedRectangle(S(564, 15, 62, 24), 4.0f);
    g.setColour(juce::Colour(0xFFF5B942));
    g.setFont(juce::FontOptions(9.5f * sy, juce::Font::bold));
    g.drawText(pInfo.badge, S(564, 15, 62, 24), juce::Justification::centred);

    const auto viewport = S(188.0f, 68.0f, 636.0f, 296.0f);
    g.setColour(juce::Colour(0xFF111417));
    g.fillRoundedRectangle(viewport, 7.0f);

    if (cutawayCrossfade < 1.0f && previousCutawayImage.isValid())
    {
        g.setOpacity(1.0f);
        g.drawImage(previousCutawayImage, viewport, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
        g.setOpacity(cutawayCrossfade);
    }
    if (currentCutawayImage.isValid() && viewportMode == ViewportMode::Stage)
        g.drawImage(currentCutawayImage, viewport, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
    g.setOpacity(1.0f);

    g.setColour(juce::Colour(0xFFD6D2C9).withAlpha(0.45f));
    g.drawRoundedRectangle(viewport, 7.0f, 1.5f);

    const auto& t = processor.getTelemetry();
    const juce::String hud = juce::String::formatted("IN %+.1f   |   DE-ESS %.1f   |   RIDE %+.1f   |   DUCK %.1f dB",
                                                     t.inputDb.load(std::memory_order_relaxed),
                                                     t.deEssGrDb.load(std::memory_order_relaxed),
                                                     t.rideDb.load(std::memory_order_relaxed),
                                                     t.duckGrDb.load(std::memory_order_relaxed));
    g.setColour(juce::Colour(0xE0111417));
    g.fillRoundedRectangle(viewport.getX() + 10.0f * sx, viewport.getY() + 8.0f * sy,
                           viewport.getWidth() - 185.0f * sx, 22.0f * sy, 4.0f);
    g.setColour(juce::Colour(0xFFF0EDE6));
    g.setFont(juce::FontOptions(10.2f * sy, juce::Font::bold));
    g.drawText(hud, viewport.getX() + 14.0f * sx, viewport.getY() + 8.0f * sy,
               viewport.getWidth() - 193.0f * sx, 22.0f * sy, juce::Justification::centred);

    drawViewportOverlay(g, viewport, sx, sy);

    drawLedMeter(g, S(834.0f, 68.0f, 22.0f, 296.0f), t.inputDb.load(std::memory_order_relaxed), "IN");
    drawLedMeter(g, S(862.0f, 68.0f, 22.0f, 296.0f), t.outLeftDb.load(std::memory_order_relaxed), "L");
    drawLedMeter(g, S(890.0f, 68.0f, 22.0f, 296.0f), t.outRightDb.load(std::memory_order_relaxed), "R");

    const auto cueDeck = S(18.0f, 376.0f, kBaseWidth - 36.0f, 44.0f);
    g.setColour(juce::Colour(0xFF232220));
    g.fillRoundedRectangle(cueDeck, 6.0f);
    g.setColour(juce::Colour(0xFFE6E3DC).withAlpha(0.24f));
    g.drawRoundedRectangle(cueDeck, 6.0f, 1.0f);

    const bool isRead = (processor.getTimelineEngine().getMode() == TimelineCurveEngine::Mode::ReadEdit);
    g.setColour(isRead ? juce::Colour(0xFFF5B942) : juce::Colour(0xFFE6E3DC));
    g.setFont(juce::FontOptions(9.8f * sy, juce::Font::bold));
    g.drawText(isRead ? "EMOTION RIDER [CURVE OVERRIDE]" : "6-CUE EMOTION RIDER",
               S(30.0f, 390.0f, 215.0f, 16.0f), juce::Justification::left);

    const auto podA = S(18.0f, 430.0f, 444.0f, 178.0f);
    const auto podB = S(470.0f, 430.0f, 342.0f, 178.0f);
    const auto podC = S(820.0f, 430.0f, 302.0f, 178.0f);

    auto drawPodFrame = [&](juce::Rectangle<float> r, const char* title)
    {
        g.setColour(juce::Colour(0xFF262523));
        g.fillRoundedRectangle(r, 7.0f);
        g.setColour(juce::Colour(0xFFE6E3DC).withAlpha(0.25f));
        g.drawRoundedRectangle(r, 7.0f, 1.0f);
        g.setColour(juce::Colour(0xFFE6E3DC));
        g.setFont(juce::FontOptions(9.8f * sy, juce::Font::bold));
        g.drawText(title, r.getX() + 12.0f * sx, r.getY() + 7.0f * sy, r.getWidth() - 24.0f * sx, 15.0f * sy, juce::Justification::left);
    };

    drawPodFrame(podA, "PRE-CONDITIONING (40Hz - 22kHz)");
    drawPodFrame(podB, "SPACE GEOMETRY (HALL & WIDTH)");
    drawPodFrame(podC, "TAIL DYNAMICS (DE-MUD & DUCK)");

    const float botY = static_cast<float>(getHeight()) - 48.0f * sy;
    const float botH = 48.0f * sy;
    juce::ColourGradient botRail(juce::Colour(0xFFDEDAD1), 0.0f, botY,
                                 juce::Colour(0xFFB5B1A8), 0.0f, botY + botH, false);
    g.setGradientFill(botRail);
    g.fillRect(0.0f, botY, static_cast<float>(getWidth()), botH);
    g.setColour(juce::Colour(0xFF161614));
    g.fillRect(0.0f, botY, static_cast<float>(getWidth()), 2.0f);
}

void SpaceweaveAudioProcessorEditor::resized()
{
    const float sx = static_cast<float>(getWidth()) / kBaseWidth;
    const float sy = static_cast<float>(getHeight()) / kBaseHeight;
    auto R = [&](float x, float y, float w, float h) -> juce::Rectangle<int>
    {
        return juce::Rectangle<float>(x * sx, y * sy, w * sx, h * sy).toNearestInt();
    };

    prevPresetBtn.setBounds(R(314, 14, 28, 26));
    nextPresetBtn.setBounds(R(630, 14, 28, 26));
    hallLockBtn.setBounds(R(672, 14, 106, 26));
    bypassBtn.setBounds(R(786, 14, 86, 26));
    openGraphBtn.setBounds(R(992, 12, 126, 30));

    vpStageBtn.setBounds(R(646, 75, 54, 20));
    vpEqMudBtn.setBounds(R(704, 75, 56, 20));
    vpRiderBtn.setBounds(R(764, 75, 52, 20));

    stageRoomLabel.setBounds(R(22, 68, 152, 16));
    stageRoomSlider.setBounds(R(34, 86, 128, 126));
    roomHallLabel.setBounds(R(22, 224, 152, 16));
    roomHallSlider.setBounds(R(34, 242, 128, 126));

    hallDecayLabel.setBounds(R(942, 68, 176, 16));
    hallDecaySlider.setBounds(R(966, 86, 128, 126));
    riderDepthLabel.setBounds(R(942, 224, 176, 16));
    riderDepthSlider.setBounds(R(966, 242, 128, 126));

    const float cueStartX = 252.0f;
    const float cueW = 140.0f;
    const float cueGap = 7.0f;
    for (size_t i = 0; i < emotionCueBtns.size(); ++i)
        emotionCueBtns[i].setBounds(R(cueStartX + static_cast<float>(i) * (cueW + cueGap), 384.0f, cueW, 28.0f));

    juce::Slider* podASliders[] = { &preHpfSlider, &hiShelfSlider, &deEssSlider, &preDelaySlider };
    juce::Label*  podALabels[]  = { &preHpfLabel,  &hiShelfLabel,  &deEssLabel,  &preDelayLabel };
    for (int i = 0; i < 4; ++i)
    {
        podALabels[i]->setBounds(R(28.0f + i * 108.0f, 454.0f, 98.0f, 15.0f));
        podASliders[i]->setBounds(R(30.0f + i * 108.0f, 470.0f, 94.0f, 126.0f));
    }

    juce::Slider* podBSliders[] = { &hallDampSlider, &hallModSlider, &stereoWidthSlider };
    juce::Label*  podBLabels[]  = { &hallDampLabel,  &hallModLabel,  &stereoWidthLabel };
    for (int i = 0; i < 3; ++i)
    {
        podBLabels[i]->setBounds(R(480.0f + i * 108.0f, 454.0f, 98.0f, 15.0f));
        podBSliders[i]->setBounds(R(482.0f + i * 108.0f, 470.0f, 94.0f, 126.0f));
    }

    juce::Slider* podCSliders[] = { &deMudSlider, &leadDuckSlider };
    juce::Label*  podCLabels[]  = { &deMudLabel,  &leadDuckLabel };
    for (int i = 0; i < 2; ++i)
    {
        podCLabels[i]->setBounds(R(830.0f + i * 144.0f, 454.0f, 134.0f, 15.0f));
        podCSliders[i]->setBounds(R(842.0f + i * 144.0f, 470.0f, 110.0f, 126.0f));
    }

    const float botY = kBaseHeight - 40.0f;
    wetBusBtn.setBounds(R(42.0f, botY, 126.0f, 26.0f));
    wetMixLabel.setBounds(R(180.0f, botY - 2.0f, 76.0f, 13.0f));
    wetMixSlider.setBounds(R(256.0f, botY - 8.0f, 84.0f, 38.0f));
    erToHallLabel.setBounds(R(356.0f, botY - 2.0f, 76.0f, 13.0f));
    erToHallSlider.setBounds(R(432.0f, botY - 8.0f, 84.0f, 38.0f));

    const float fontScale = std::min(sx, sy);
    const auto primaryFont = juce::FontOptions(10.5f * fontScale, juce::Font::bold);
    const auto podFont     = juce::FontOptions(9.5f * fontScale, juce::Font::bold);
    const int tbW = juce::roundToInt(58.0f * sx);
    const int tbH = juce::roundToInt(15.0f * sy);

    juce::Label* primaryLabels[]   = { &stageRoomLabel, &roomHallLabel, &hallDecayLabel, &riderDepthLabel };
    juce::Slider* primarySliders[] = { &stageRoomSlider, &roomHallSlider, &hallDecaySlider, &riderDepthSlider };
    for (int i = 0; i < 4; ++i)
    {
        primaryLabels[i]->setFont(primaryFont);
        primarySliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, tbW, tbH);
    }

    for (int i = 0; i < 4; ++i)
    {
        podALabels[i]->setFont(podFont);
        podASliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, tbW, tbH);
    }
    for (int i = 0; i < 3; ++i)
    {
        podBLabels[i]->setFont(podFont);
        podBSliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, tbW, tbH);
    }
    for (int i = 0; i < 2; ++i)
    {
        podCLabels[i]->setFont(podFont);
        podCSliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, tbW, tbH);
    }

    if (graphModal != nullptr)
        graphModal->setBounds(getLocalBounds());
}
