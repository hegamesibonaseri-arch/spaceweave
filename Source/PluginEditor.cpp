#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
constexpr float kBaseWidth  = 1080.0f;
constexpr float kBaseHeight = 620.0f;
} // namespace

// ============================================================================
// Machined-Aluminum Rotary Encoder & Hardware Push-Button LookAndFeel
// ============================================================================
SpaceweaveLookAndFeel::SpaceweaveLookAndFeel()
{
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1D232C));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFFF5B942));
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFB4C4D6));
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xFF12161C));
    setColour(juce::ToggleButton::textColourId, juce::Colour(0xFFE2ECF6));
}

void SpaceweaveLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPos, float rotaryStartAngle,
                                             float rotaryEndAngle, juce::Slider& slider)
{
    const float radius = static_cast<float>(juce::jmin(width, height)) * 0.37f;
    const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    const bool isGold = slider.getProperties().getWithDefault("goldAccent", false);
    const juce::Colour accent = isGold ? juce::Colour(0xFFF5B942) : juce::Colour(0xFF38BDF8);
    const float arcR = radius + 6.5f;

    // Recessed LED channel well
    juce::Path bgArc;
    bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(juce::Colour(0xFF0A0D12));
    g.strokePath(bgArc, juce::PathStrokeType(5.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.strokePath(bgArc, juce::PathStrokeType(1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active illuminated LED arc (soft outer bloom + crisp core)
    if (sliderPos > 0.001f)
    {
        juce::Path valArc;
        valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(accent.withAlpha(0.16f));
        g.strokePath(valArc, juce::PathStrokeType(11.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(accent.withAlpha(0.36f));
        g.strokePath(valArc, juce::PathStrokeType(6.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(accent.brighter(0.25f));
        g.strokePath(valArc, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 3D cast drop shadow under knob body
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(cx - radius + 1.5f, cy - radius + 3.5f, radius * 2.0f, radius * 2.0f);

    // Dark anodized knurled skirt
    const float skirtR = radius * 1.03f;
    g.setColour(juce::Colour(0xFF14181F));
    g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

    // Machined brushed-aluminum 3D cap
    juce::ColourGradient capGrad(juce::Colour(0xFF8C99A8), cx - radius * 0.55f, cy - radius * 0.65f,
                                 juce::Colour(0xFF1F2630), cx + radius * 0.60f, cy + radius * 0.65f, false);
    capGrad.addColour(0.45, juce::Colour(0xFF4F5B69));
    g.setGradientFill(capGrad);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    // Specular chamfered outer rim
    juce::ColourGradient rimGrad(juce::Colours::white.withAlpha(0.48f), cx - radius, cy - radius,
                                 juce::Colours::black.withAlpha(0.55f), cx + radius, cy + radius, false);
    g.setGradientFill(rimGrad);
    g.drawEllipse(cx - radius + 0.6f, cy - radius + 0.6f, (radius - 0.6f) * 2.0f, (radius - 0.6f) * 2.0f, 1.3f);

    // Inner spun-aluminum top face
    const float innerR = radius * 0.78f;
    juce::ColourGradient faceGrad(juce::Colour(0xFF6B7786), cx - innerR * 0.5f, cy - innerR * 0.5f,
                                  juce::Colour(0xFF2B333E), cx + innerR * 0.6f, cy + innerR * 0.6f, false);
    g.setGradientFill(faceGrad);
    g.fillEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 0.9f);

    // Machined pointer notch
    juce::Path pointer;
    pointer.addRoundedRectangle(-1.8f, -radius + 2.5f, 3.6f, radius * 0.52f, 1.6f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillPath(pointer, juce::AffineTransform::translation(0.8f, 1.0f));
    g.setColour(juce::Colour(0xFFF0F5FA));
    g.fillPath(pointer);
}

void SpaceweaveLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                                 const juce::Colour&,
                                                 bool isHighlighted, bool isDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    const bool isOn = button.getToggleState();
    const float corner = 4.0f;

    // Subtle recessed slot shadow
    g.setColour(juce::Colours::black.withAlpha(0.50f));
    g.fillRoundedRectangle(bounds.translated(0.0f, 1.2f), corner);

    if (isOn)
    {
        // Backlit warm-gold hardware keycap (e.g., active Emotion Cue)
        g.setColour(juce::Colour(0xFFF5B942).withAlpha(0.22f));
        g.fillRoundedRectangle(bounds.expanded(1.5f), corner + 1.0f);

        juce::ColourGradient onGrad(juce::Colour(0xFFFCD36A), bounds.getX(), bounds.getY(),
                                    juce::Colour(0xFFE09524), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(onGrad);
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);
    }
    else
    {
        const auto topCol = isDown ? juce::Colour(0xFF1A2028)
                          : (isHighlighted ? juce::Colour(0xFF333C47) : juce::Colour(0xFF2A313B));
        const auto botCol = isDown ? juce::Colour(0xFF12161C) : juce::Colour(0xFF171C24);

        juce::ColourGradient offGrad(topCol, bounds.getX(), bounds.getY(),
                                     botCol, bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(offGrad);
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(juce::Colours::white.withAlpha(isHighlighted ? 0.24f : 0.14f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);
    }
}

void SpaceweaveLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button,
                                           bool, bool)
{
    const bool isOn = button.getToggleState();
    g.setFont(juce::FontOptions(juce::jlimit(9.5f, 12.5f, static_cast<float>(button.getHeight()) * 0.44f), juce::Font::bold));
    g.setColour(isOn ? juce::Colour(0xFF14181F) : juce::Colour(0xFFD5E1EE));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(4, 2),
                     juce::Justification::centred, 1);
}

void SpaceweaveLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                             bool isHighlighted, bool isDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    const bool isOn = button.getToggleState();
    const bool isBypass = button.getButtonText().containsIgnoreCase("BYPASS");
    const float corner = 4.0f;

    g.setColour(juce::Colours::black.withAlpha(0.50f));
    g.fillRoundedRectangle(bounds.translated(0.0f, 1.2f), corner);

    if (isOn)
    {
        const juce::Colour topCol = isBypass ? juce::Colour(0xFFF5B942) : juce::Colour(0xFF67D2FF);
        const juce::Colour botCol = isBypass ? juce::Colour(0xFFD97706) : juce::Colour(0xFF28A4E0);

        g.setColour(topCol.withAlpha(0.24f));
        g.fillRoundedRectangle(bounds.expanded(1.5f), corner + 1.0f);

        juce::ColourGradient onGrad(topCol, bounds.getX(), bounds.getY(),
                                    botCol, bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(onGrad);
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);
    }
    else
    {
        const auto topCol = isDown ? juce::Colour(0xFF1A2028)
                          : (isHighlighted ? juce::Colour(0xFF333C47) : juce::Colour(0xFF28303A));
        const auto botCol = isDown ? juce::Colour(0xFF12161C) : juce::Colour(0xFF151A22);

        juce::ColourGradient offGrad(topCol, bounds.getX(), bounds.getY(),
                                     botCol, bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(offGrad);
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(juce::Colours::white.withAlpha(isHighlighted ? 0.24f : 0.14f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);
    }

    g.setFont(juce::FontOptions(juce::jlimit(9.5f, 12.0f, static_cast<float>(button.getHeight()) * 0.44f), juce::Font::bold));
    g.setColour(isOn ? juce::Colour(0xFF0B1117) : juce::Colour(0xFFD5E1EE));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(6, 2),
                     juce::Justification::centred, 1);
}

// ============================================================================
// Expandable Full-Window Leveling History & Manual Curve Editor Modal
// ============================================================================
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

    modeLiveBtn.onClick = [this] { processor.getTimelineEngine().setMode(TimelineCurveEngine::Mode::LiveWrite); syncControlStates(); repaint(); };
    modeReadBtn.onClick = [this] { processor.getTimelineEngine().setMode(TimelineCurveEngine::Mode::ReadEdit); syncControlStates(); repaint(); };
    barsBtn.onClick = [this]
    {
        auto& tl = processor.getTimelineEngine();
        const int nextBars = (tl.getSongBars() == 8) ? 16 : 8;
        tl.setSongBars(nextBars);
        syncControlStates();
        repaint();
    };
    smoothBtn.onClick = [this] { smoothCurveBins(); };
    clearBtn.onClick  = [this] { clearCurveBins(); };
    closeBtn.onClick  = [this] { if (onClose) onClose(); };

    syncControlStates();
    startTimerHz(30);
}

LevelingCurveModalComponent::~LevelingCurveModalComponent() { stopTimer(); }

void LevelingCurveModalComponent::syncControlStates()
{
    const auto& tl = processor.getTimelineEngine();
    const bool isLive = (tl.getMode() == TimelineCurveEngine::Mode::LiveWrite);
    modeLiveBtn.setToggleState(isLive, juce::dontSendNotification);
    modeReadBtn.setToggleState(!isLive, juce::dontSendNotification);
    barsBtn.setButtonText(juce::String(tl.getSongBars()) + " BARS");
}

void LevelingCurveModalComponent::timerCallback()
{
    syncControlStates();
    repaint();
}

juce::Rectangle<float> LevelingCurveModalComponent::getPlotBounds() const
{
    auto area = getLocalBounds().toFloat().reduced(24.0f);
    area.removeFromTop(58.0f);
    area.removeFromBottom(24.0f);
    return area;
}

void LevelingCurveModalComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xE8070B10));

    auto modalRect = getLocalBounds().toFloat().reduced(14.0f);
    g.setColour(juce::Colour(0xFF10161E));
    g.fillRoundedRectangle(modalRect, 10.0f);
    g.setColour(juce::Colour(0xFF38BDF8).withAlpha(0.55f));
    g.drawRoundedRectangle(modalRect, 10.0f, 1.5f);

    const auto& tl = processor.getTimelineEngine();
    const int totalBars = std::max(1, tl.getSongBars());
    const double qPerBar = std::max(0.25, tl.getQuartersPerBar());
    const double totalQ = static_cast<double>(totalBars) * qPerBar;
    const double rawPpq = tl.getCurrentPpq();
    double wrappedPpq = (std::isfinite(rawPpq) && rawPpq > 0.0) ? std::fmod(rawPpq, totalQ) : 0.0;
    if (wrappedPpq < 0.0)
        wrappedPpq += totalQ;
    const double beatUnitQ = 4.0 / static_cast<double>(std::max(1, tl.getTimeSigDenominator()));
    const int currentBar  = juce::jlimit(1, totalBars, static_cast<int>(std::floor(wrappedPpq / qPerBar)) + 1);
    const int currentBeat = std::max(1, static_cast<int>(std::floor(std::fmod(wrappedPpq, qPerBar) / beatUnitQ)) + 1);

    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    g.drawText("LEVELING HISTORY & CURVE EDITOR (DAW TIMELINE SYNC)",
               juce::Rectangle<float>(modalRect.getX() + 16.0f, modalRect.getY() + 14.0f, 400.0f, 22.0f),
               juce::Justification::left);

    g.setColour(juce::Colour(0xFFF5B942));
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.drawText(juce::String::formatted("BAR %02d.%d (%d/%d)  |  %.1f BPM  |  %s",
                                       currentBar, currentBeat, tl.getTimeSigNumerator(), tl.getTimeSigDenominator(), tl.getCurrentBpm(),
                                       tl.getMode() == TimelineCurveEngine::Mode::LiveWrite ? "LIVE WRITE" : "READ / EDIT"),
               juce::Rectangle<float>(modalRect.getX() + 16.0f, modalRect.getY() + 34.0f, 340.0f, 18.0f),
               juce::Justification::left);

    const auto plot = getPlotBounds();
    g.setColour(juce::Colour(0xFF080D13));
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
        g.setColour(isZero ? juce::Colour(0xFFF5B942) : juce::Colour(0xFF9CB0C7));
        g.drawText((tickDb > 0.0f ? "+" : "") + juce::String(tickDb, 0) + " dB",
                   juce::Rectangle<float>(plot.getX() + 6.0f, y - 9.0f, 48.0f, 18.0f),
                   juce::Justification::left);
    }

    for (int bar = 0; bar < totalBars; ++bar)
    {
        const float x = plot.getX() + (static_cast<float>(bar) / static_cast<float>(totalBars)) * plot.getWidth();
        g.setColour(juce::Colour(0xFF38BDF8).withAlpha(0.18f));
        g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
        g.setColour(juce::Colour(0xFF9CB0C7));
        g.drawText("BAR " + juce::String(bar + 1),
                   juce::Rectangle<float>(x + 4.0f, plot.getY() + 4.0f, 52.0f, 16.0f),
                   juce::Justification::left);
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

    g.setColour(juce::Colour(0xFF38BDF8).withAlpha(0.18f));
    g.fillPath(fillPath);
    g.setColour(juce::Colour(0xFF38BDF8));
    g.strokePath(curvePath, juce::PathStrokeType(2.5f));

    const float playNorm = static_cast<float>(tl.getCurrentBin()) / static_cast<float>(TimelineCurveEngine::kTotalBins - 1);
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
    syncControlStates();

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

// ============================================================================
// Main Spaceweave Rack Console Editor (Resizable HiDPI + Full APVTS Parity)
// ============================================================================
SpaceweaveAudioProcessorEditor::SpaceweaveAudioProcessorEditor(SpaceweaveAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setLookAndFeel(&lnf);

    // Constrained proportional resizing for HiDPI / 4K / laptop screens
    setResizable(true, true);
    if (auto* boundsConstrainer = getConstrainer())
        boundsConstrainer->setFixedAspectRatio(static_cast<double>(kBaseWidth) / static_cast<double>(kBaseHeight));
    setResizeLimits(880, 505, 1728, 992);

    auto& apvts = processor.getApvts();
    emotionCueRaw = apvts.getRawParameterValue("emotionCue");

    configureKnob(stageRoomSlider,  stageRoomLabel,  "STAGE ROOM",  false);
    configureKnob(roomHallSlider,   roomHallLabel,   "ROOM / HALL", false);
    configureKnob(hallDecaySlider,  hallDecayLabel,  "HALL DECAY",  true);
    configureKnob(riderDepthSlider, riderDepthLabel, "RIDER DEPTH", true);

    configureKnob(preHpfSlider,   preHpfLabel,   "PRE-HPF",     false);
    configureKnob(hiShelfSlider,  hiShelfLabel,  "HI-SHELF",    false);
    configureKnob(deEssSlider,    deEssLabel,    "DE-ESS 6.8K", true);
    configureKnob(preDelaySlider, preDelayLabel, "PRE-DELAY",   false);
    configureKnob(deMudSlider,    deMudLabel,    "4B DE-MUD",   false);
    configureKnob(leadDuckSlider, leadDuckLabel, "LEAD DUCK",   true);
    configureKnob(wetMixSlider,   wetMixLabel,   "INSERT MIX",  false);

    stageRoomAtt  = std::make_unique<SliderAttachment>(apvts, "stageRoom",     stageRoomSlider);
    roomHallAtt   = std::make_unique<SliderAttachment>(apvts, "roomHallBlend", roomHallSlider);
    hallDecayAtt  = std::make_unique<SliderAttachment>(apvts, "hallDecay",     hallDecaySlider);
    riderDepthAtt = std::make_unique<SliderAttachment>(apvts, "riderDepth",    riderDepthSlider);

    preHpfAtt   = std::make_unique<SliderAttachment>(apvts, "preHpfHz",    preHpfSlider);
    hiShelfAtt  = std::make_unique<SliderAttachment>(apvts, "hiShelfDb",   hiShelfSlider);
    deEssAtt    = std::make_unique<SliderAttachment>(apvts, "deEssAmount", deEssSlider);
    preDelayAtt = std::make_unique<SliderAttachment>(apvts, "preDelayMs",  preDelaySlider);
    deMudAtt    = std::make_unique<SliderAttachment>(apvts, "deMudAmount", deMudSlider);
    leadDuckAtt = std::make_unique<SliderAttachment>(apvts, "leadDuck",    leadDuckSlider);
    wetMixAtt   = std::make_unique<SliderAttachment>(apvts, "wetMix",      wetMixSlider);

    for (size_t i = 0; i < emotionCueBtns.size(); ++i)
    {
        emotionCueBtns[i].setClickingTogglesState(false);
        emotionCueBtns[i].onClick = [this, idx = static_cast<int>(i)] { selectEmotionCue(idx); };
        addAndMakeVisible(emotionCueBtns[i]);
    }

    addAndMakeVisible(prevPresetBtn);
    addAndMakeVisible(nextPresetBtn);
    addAndMakeVisible(wetBusBtn);
    addAndMakeVisible(bypassBtn);
    addAndMakeVisible(openGraphBtn);

    wetBusAtt = std::make_unique<ButtonAttachment>(apvts, "wetBusMode", wetBusBtn);
    bypassAtt = std::make_unique<ButtonAttachment>(apvts, "bypass", bypassBtn);

    prevPresetBtn.onClick = [this]
    {
        const int n = std::max(1, processor.getNumPrograms());
        selectPreset((activePresetIndex + n - 1) % n);
    };
    nextPresetBtn.onClick = [this]
    {
        const int n = std::max(1, processor.getNumPrograms());
        selectPreset((activePresetIndex + 1) % n);
    };
    openGraphBtn.onClick  = [this] { openGraphModal(); };

    activePresetIndex = juce::jlimit(0, std::max(0, processor.getNumPrograms() - 1), processor.getCurrentProgram());
    lastRenderedPreset = activePresetIndex;
    currentCutawayImage = getCutawayImageForPreset(activePresetIndex);
    updateEmotionCueButtonStates();

    // Call setSize after configuring all child knobs/labels so resized() applies final scaled fonts & layout
    setSize(static_cast<int>(kBaseWidth), static_cast<int>(kBaseHeight));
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
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xFFE2ECF6));
    slider.getProperties().set("goldAccent", goldAccent);
    addAndMakeVisible(slider);

    label.setText(title, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    label.setColour(juce::Label::textColourId, juce::Colour(0xFF9CB0C7));
    addAndMakeVisible(label);
}

void SpaceweaveAudioProcessorEditor::timerCallback()
{
    bool needsRepaint = false;

    const int procPreset = juce::jlimit(0, std::max(0, processor.getNumPrograms() - 1), processor.getCurrentProgram());
    if (procPreset != activePresetIndex)
    {
        if (currentCutawayImage.isValid())
        {
            previousCutawayImage = currentCutawayImage;
            cutawayCrossfade = 0.0f;
        }
        activePresetIndex = procPreset;
        currentCutawayImage = getCutawayImageForPreset(activePresetIndex);
        needsRepaint = true;
    }

    if (cutawayCrossfade < 1.0f)
    {
        cutawayCrossfade = std::min(1.0f, cutawayCrossfade + 0.22f); // ~150 ms crossfade at 30 Hz
        needsRepaint = true;
    }

    int activeCue = 2;
    if (emotionCueRaw != nullptr)
    {
        const float rawCue = emotionCueRaw->load(std::memory_order_relaxed);
        activeCue = std::isfinite(rawCue) ? juce::jlimit(0, 5, juce::roundToInt(rawCue)) : 2;
    }
    if (activeCue != lastRenderedCue)
    {
        lastRenderedCue = activeCue;
        updateEmotionCueButtonStates();
        needsRepaint = true;
    }

    const auto& t = processor.getTelemetry();
    const float inDb    = t.inputDb.load(std::memory_order_relaxed);
    const float outDb   = std::max(t.outLeftDb.load(std::memory_order_relaxed),
                                   t.outRightDb.load(std::memory_order_relaxed));
    const float deEssDb = t.deEssGrDb.load(std::memory_order_relaxed);
    const float rideDb  = t.rideDb.load(std::memory_order_relaxed);
    const float duckDb  = t.duckGrDb.load(std::memory_order_relaxed);

    if (activePresetIndex != lastRenderedPreset
        || std::abs(inDb - lastRenderedInDb) > 0.15f
        || std::abs(outDb - lastRenderedOutDb) > 0.15f
        || std::abs(deEssDb - lastRenderedDeEssDb) > 0.10f
        || std::abs(rideDb - lastRenderedRideDb) > 0.10f
        || std::abs(duckDb - lastRenderedDuckDb) > 0.10f)
    {
        lastRenderedPreset = activePresetIndex;
        lastRenderedInDb = inDb;
        lastRenderedOutDb = outDb;
        lastRenderedDeEssDb = deEssDb;
        lastRenderedRideDb = rideDb;
        lastRenderedDuckDb = duckDb;
        needsRepaint = true;
    }

    if (needsRepaint)
        repaint();
}

void SpaceweaveAudioProcessorEditor::selectPreset(int newIndex)
{
    const int clamped = juce::jlimit(0, std::max(0, processor.getNumPrograms() - 1), newIndex);
    if (clamped != activePresetIndex && currentCutawayImage.isValid())
    {
        previousCutawayImage = currentCutawayImage;
        cutawayCrossfade = 0.0f;
    }
    activePresetIndex = clamped;
    processor.setCurrentProgram(activePresetIndex);
    currentCutawayImage = getCutawayImageForPreset(activePresetIndex);
    repaint();
}

void SpaceweaveAudioProcessorEditor::selectEmotionCue(int cueIndex)
{
    if (auto* param = processor.getApvts().getParameter("emotionCue"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(juce::jlimit(0, 5, cueIndex))));
        param->endChangeGesture();
    }
    updateEmotionCueButtonStates();
}

void SpaceweaveAudioProcessorEditor::updateEmotionCueButtonStates()
{
    int activeCue = 2;
    if (emotionCueRaw != nullptr)
    {
        const float rawCue = emotionCueRaw->load(std::memory_order_relaxed);
        activeCue = std::isfinite(rawCue) ? juce::jlimit(0, 5, juce::roundToInt(rawCue)) : 2;
    }

    for (size_t i = 0; i < emotionCueBtns.size(); ++i)
        emotionCueBtns[i].setToggleState(static_cast<int>(i) == activeCue, juce::dontSendNotification);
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
        juce::Component::SafePointer<SpaceweaveAudioProcessorEditor> safeThis(this);
        graphModal = std::make_unique<LevelingCurveModalComponent>(processor, [safeThis]
        {
            juce::MessageManager::callAsync([safeThis]
            {
                if (safeThis != nullptr)
                    safeThis->closeGraphModal();
            });
        });
        addAndMakeVisible(*graphModal);
        graphModal->setBounds(getLocalBounds());
        graphModal->grabKeyboardFocus();
    }
}

void SpaceweaveAudioProcessorEditor::closeGraphModal()
{
    graphModal.reset();
    openGraphBtn.grabKeyboardFocus();
    repaint();
}

void SpaceweaveAudioProcessorEditor::drawLedMeter(juce::Graphics& g, juce::Rectangle<float> bounds,
                                                  float db, const juce::String& caption)
{
    // Recessed dark meter well with metallic lip
    auto well = bounds.withTrimmedBottom(15.0f);
    g.setColour(juce::Colour(0xFF0A0D12));
    g.fillRoundedRectangle(well, 3.5f);
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.drawRoundedRectangle(well, 3.5f, 1.0f);

    const int segments = 18;
    const float norm = juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 48.0f);
    const int litCount = static_cast<int>(std::round(norm * static_cast<float>(segments)));
    const float segH = (well.getHeight() - 6.0f) / static_cast<float>(segments);

    for (int s = 0; s < segments; ++s)
    {
        const float y = well.getBottom() - 3.0f - static_cast<float>(s + 1) * segH;
        const bool lit = s < litCount;
        juce::Colour col = (s >= 15) ? juce::Colour(0xFFF5B942)
                         : (s >= 11) ? juce::Colour(0xFF34D399)
                                     : juce::Colour(0xFF38BDF8);
        if (lit)
        {
            g.setColour(col.withAlpha(0.28f));
            g.fillRoundedRectangle(well.getX() + 2.0f, y + 0.5f, well.getWidth() - 4.0f, segH - 1.0f, 1.8f);
            g.setColour(col.brighter(0.18f));
            g.fillRoundedRectangle(well.getX() + 3.5f, y + 1.2f, well.getWidth() - 7.0f, segH - 2.4f, 1.2f);
        }
        else
        {
            g.setColour(col.withAlpha(0.11f));
            g.fillRoundedRectangle(well.getX() + 3.5f, y + 1.2f, well.getWidth() - 7.0f, segH - 2.4f, 1.2f);
        }
    }

    g.setColour(juce::Colour(0xFFB4C4D6));
    g.setFont(juce::FontOptions(9.2f, juce::Font::bold));
    g.drawText(caption,
               juce::Rectangle<float>(bounds.getX(), bounds.getBottom() - 14.0f, bounds.getWidth(), 13.0f),
               juce::Justification::centred);
}

void SpaceweaveAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float sx = static_cast<float>(getWidth()) / kBaseWidth;
    const float sy = static_cast<float>(getHeight()) / kBaseHeight;
    auto S = [&](float x, float y, float w, float h) -> juce::Rectangle<float>
    {
        return { x * sx, y * sy, w * sx, h * sy };
    };
    auto drawRackScrew = [&](float cx, float cy, float r)
    {
        const float rx = cx * sx;
        const float ry = cy * sy;
        const float rr = r * std::min(sx, sy);
        g.setColour(juce::Colours::black.withAlpha(0.65f));
        g.fillEllipse(rx - rr - 1.0f, ry - rr - 0.5f, (rr + 1.0f) * 2.0f, (rr + 1.0f) * 2.0f);
        juce::ColourGradient sg(juce::Colour(0xFF4A5360), rx - rr, ry - rr,
                                juce::Colour(0xFF151920), rx + rr, ry + rr, false);
        g.setGradientFill(sg);
        g.fillEllipse(rx - rr, ry - rr, rr * 2.0f, rr * 2.0f);
        g.setColour(juce::Colour(0xFF0A0D12));
        g.drawLine(rx - rr * 0.45f, ry, rx + rr * 0.45f, ry, 1.2f);
        g.drawLine(rx, ry - rr * 0.45f, rx, ry + rr * 0.45f, 1.2f);
    };

    // Brushed gunmetal rack faceplate
    juce::ColourGradient bg(juce::Colour(0xFF212833), 0.0f, 0.0f,
                            juce::Colour(0xFF0E1218), 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(bg);
    g.fillAll();

    // Subtle horizontal brushed-aluminum grain
    g.setColour(juce::Colours::white.withAlpha(0.018f));
    for (int y = 0; y < getHeight(); y += 3)
        g.drawHorizontalLine(y, 0.0f, static_cast<float>(getWidth()));

    // Header bar with glowing cyan light-pipe divider
    const float headerH = 54.0f * sy;
    juce::ColourGradient headerGrad(juce::Colour(0xFF141A22), 0.0f, 0.0f,
                                    juce::Colour(0xFF0B0F15), 0.0f, headerH, false);
    g.setGradientFill(headerGrad);
    g.fillRect(0.0f, 0.0f, static_cast<float>(getWidth()), headerH);

    // Top metallic faceplate lip
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawHorizontalLine(0, 0.0f, static_cast<float>(getWidth()));

    // Glowing cyan accent strip under header
    g.setColour(juce::Colour(0xFF38BDF8).withAlpha(0.22f));
    g.fillRect(0.0f, headerH - 2.0f, static_cast<float>(getWidth()), 5.0f);
    g.setColour(juce::Colour(0xFF5CD1FF).withAlpha(0.92f));
    g.drawHorizontalLine(juce::roundToInt(headerH), 0.0f, static_cast<float>(getWidth()));

    drawRackScrew(10.0f, 27.0f, 4.2f);
    drawRackScrew(kBaseWidth - 10.0f, 27.0f, 4.2f);

    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions(18.0f * sy, juce::Font::bold));
    g.drawText("SPACEWEAVE", S(22, 12, 160, 28), juce::Justification::left);

    g.setColour(juce::Colour(0xFF38BDF8));
    g.setFont(juce::FontOptions(10.5f * sy, juce::Font::bold));
    g.drawText("SCORING STAGE + HALL & EMOTION RIDER", S(164, 18, 300, 18), juce::Justification::left);

    // Central 3D architectural viewport with recessed glass bezel
    const auto viewport = S(186.0f, 70.0f, 608.0f, 302.0f);
    g.setColour(juce::Colours::black.withAlpha(0.65f));
    g.fillRoundedRectangle(viewport.expanded(3.0f), 9.0f);
    g.setColour(juce::Colours::black);
    g.fillRoundedRectangle(viewport, 7.0f);

    if (cutawayCrossfade < 1.0f && previousCutawayImage.isValid())
    {
        g.setOpacity(1.0f);
        g.drawImage(previousCutawayImage, viewport, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
        g.setOpacity(cutawayCrossfade);
    }
    if (currentCutawayImage.isValid())
        g.drawImage(currentCutawayImage, viewport, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
    g.setOpacity(1.0f);

    // Subtle glass reflection & recessed metallic bezel
    juce::ColourGradient glassSheen(juce::Colours::white.withAlpha(0.08f), viewport.getX(), viewport.getY(),
                                    juce::Colours::transparentBlack, viewport.getX(), viewport.getY() + viewport.getHeight() * 0.35f, false);
    g.setGradientFill(glassSheen);
    g.fillRoundedRectangle(viewport, 7.0f);

    g.setColour(juce::Colour(0xFF38BDF8).withAlpha(0.32f));
    g.drawRoundedRectangle(viewport.expanded(1.0f), 8.0f, 1.5f);
    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.drawRoundedRectangle(viewport, 7.0f, 1.0f);

    // Top telemetry HUD inside viewport
    const auto& t = processor.getTelemetry();
    const juce::String hud = juce::String::formatted("%s   |   IN %+.1f   |   DE-ESS %.1f   |   RIDE %+.1f   |   DUCK %.1f dB",
                                                     processor.getProgramName(activePresetIndex).toRawUTF8(),
                                                     t.inputDb.load(std::memory_order_relaxed),
                                                     t.deEssGrDb.load(std::memory_order_relaxed),
                                                     t.rideDb.load(std::memory_order_relaxed),
                                                     t.duckGrDb.load(std::memory_order_relaxed));
    g.setColour(juce::Colour(0xDD060A10));
    g.fillRoundedRectangle(viewport.getX() + 10.0f * sx, viewport.getY() + 10.0f * sy,
                           viewport.getWidth() - 20.0f * sx, 24.0f * sy, 4.0f);
    g.setColour(juce::Colour(0xFFE2ECF6));
    g.setFont(juce::FontOptions(10.8f * sy, juce::Font::bold));
    g.drawText(hud,
               juce::Rectangle<float>(viewport.getX() + 14.0f * sx, viewport.getY() + 10.0f * sy,
                                      viewport.getWidth() - 28.0f * sx, 24.0f * sy),
               juce::Justification::centred);

    // Segmented LED Meters right of viewport
    drawLedMeter(g, S(806.0f, 70.0f, 22.0f, 302.0f), t.inputDb.load(std::memory_order_relaxed), "IN");
    drawLedMeter(g, S(834.0f, 70.0f, 22.0f, 302.0f), t.outLeftDb.load(std::memory_order_relaxed), "L");
    drawLedMeter(g, S(862.0f, 70.0f, 22.0f, 302.0f), t.outRightDb.load(std::memory_order_relaxed), "R");

    // 6-Cue Emotion Rider Deck Bezel (dark anodized hardware strip)
    const auto cueDeck = S(18.0f, 386.0f, kBaseWidth - 36.0f, 48.0f);
    juce::ColourGradient cueGrad(juce::Colour(0xFF1C2128), cueDeck.getX(), cueDeck.getY(),
                                 juce::Colour(0xFF12161C), cueDeck.getX(), cueDeck.getBottom(), false);
    g.setGradientFill(cueGrad);
    g.fillRoundedRectangle(cueDeck, 6.0f);
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawRoundedRectangle(cueDeck, 6.0f, 1.0f);
    drawRackScrew(10.0f, 410.0f, 4.0f);
    drawRackScrew(kBaseWidth - 10.0f, 410.0f, 4.0f);

    g.setColour(juce::Colour(0xFFE2ECF6));
    g.setFont(juce::FontOptions(10.0f * sy, juce::Font::bold));
    g.drawText("6-CUE EMOTION RIDER", S(30.0f, 402.0f, 150.0f, 16.0f), juce::Justification::left);

    // Bottom 7-knob conditioning bay with silkscreen header & hardware bevel
    const auto strip = S(18.0f, 446.0f, kBaseWidth - 36.0f, 158.0f);
    juce::ColourGradient stripGrad(juce::Colour(0xFF1D222A), strip.getX(), strip.getY(),
                                   juce::Colour(0xFF11151B), strip.getX(), strip.getBottom(), false);
    g.setGradientFill(stripGrad);
    g.fillRoundedRectangle(strip, 7.0f);
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawRoundedRectangle(strip, 7.0f, 1.0f);
    drawRackScrew(10.0f, 464.0f, 4.0f);
    drawRackScrew(kBaseWidth - 10.0f, 464.0f, 4.0f);
    drawRackScrew(10.0f, 592.0f, 4.0f);
    drawRackScrew(kBaseWidth - 10.0f, 592.0f, 4.0f);

    g.setColour(juce::Colour(0xFFD5E1EE));
    g.setFont(juce::FontOptions(10.2f * sy, juce::Font::bold));
    g.drawText("SIGNAL CONDITIONING: 40Hz - 22kHz  //  PRE-HPF  ->  HI-SHELF  ->  DE-ESS (6.8K)  ->  PRE-DELAY  ->  4B DE-MUD  ->  LEAD DUCK",
               juce::Rectangle<float>(strip.getX() + 14.0f * sx, strip.getY() + 8.0f * sy,
                                      strip.getWidth() - 28.0f * sx, 16.0f * sy),
               juce::Justification::left);
}

void SpaceweaveAudioProcessorEditor::resized()
{
    const float sx = static_cast<float>(getWidth()) / kBaseWidth;
    const float sy = static_cast<float>(getHeight()) / kBaseHeight;
    auto R = [&](float x, float y, float w, float h) -> juce::Rectangle<int>
    {
        return juce::Rectangle<float>(x * sx, y * sy, w * sx, h * sy).toNearestInt();
    };

    // Top bar controls
    wetBusBtn.setBounds(R(560, 14, 130, 26));
    bypassBtn.setBounds(R(700, 14, 90, 26));
    openGraphBtn.setBounds(R(930, 12, 130, 30));

    // Left flanking knobs
    stageRoomLabel.setBounds(R(26, 70, 138, 16));
    stageRoomSlider.setBounds(R(35, 88, 120, 122));
    roomHallLabel.setBounds(R(26, 226, 138, 16));
    roomHallSlider.setBounds(R(35, 244, 120, 122));

    // Right flanking knobs
    hallDecayLabel.setBounds(R(908, 70, 146, 16));
    hallDecaySlider.setBounds(R(920, 88, 120, 122));
    riderDepthLabel.setBounds(R(908, 226, 146, 16));
    riderDepthSlider.setBounds(R(920, 244, 120, 122));

    // Viewport preset steppers
    prevPresetBtn.setBounds(R(196, 336, 34, 26));
    nextPresetBtn.setBounds(R(750, 336, 34, 26));

    // 6-Cue Emotion Rider buttons
    const float cueStartX = 192.0f;
    const float cueW = 136.0f;
    const float cueGap = 8.0f;
    for (size_t i = 0; i < emotionCueBtns.size(); ++i)
        emotionCueBtns[i].setBounds(R(cueStartX + static_cast<float>(i) * (cueW + cueGap), 396.0f, cueW, 28.0f));

    // Bottom 7-knob conditioning strip
    juce::Slider* stripSliders[] = { &preHpfSlider, &hiShelfSlider, &deEssSlider, &preDelaySlider, &deMudSlider, &leadDuckSlider, &wetMixSlider };
    juce::Label*  stripLabels[]  = { &preHpfLabel,  &hiShelfLabel,  &deEssLabel,  &preDelayLabel,  &deMudLabel,  &leadDuckLabel,  &wetMixLabel };
    const float startX = 28.0f;
    const float stepX  = 148.0f;
    const float fontScale = std::min(sx, sy);
    const auto primaryFont = juce::FontOptions(10.5f * fontScale, juce::Font::bold);
    const auto stripFont   = juce::FontOptions(9.8f * fontScale, juce::Font::bold);
    const int tbW = juce::roundToInt(64.0f * sx);
    const int tbH = juce::roundToInt(16.0f * sy);

    juce::Label* primaryLabels[]   = { &stageRoomLabel, &roomHallLabel, &hallDecayLabel, &riderDepthLabel };
    juce::Slider* primarySliders[] = { &stageRoomSlider, &roomHallSlider, &hallDecaySlider, &riderDepthSlider };
    for (int i = 0; i < 4; ++i)
    {
        primaryLabels[i]->setFont(primaryFont);
        primarySliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, tbW, tbH);
    }

    for (int i = 0; i < 7; ++i)
    {
        const float fi = static_cast<float>(i);
        stripLabels[i]->setFont(stripFont);
        stripLabels[i]->setBounds(R(startX + fi * stepX, 472.0f, 136.0f, 16.0f));
        stripSliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, tbW, tbH);
        stripSliders[i]->setBounds(R(startX + fi * stepX + 16.0f, 488.0f, 104.0f, 106.0f));
    }

    if (graphModal != nullptr)
        graphModal->setBounds(getLocalBounds());
}
