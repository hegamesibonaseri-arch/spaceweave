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
// Expandable & Detachable Leveling History & Manual Curve Editor
// ============================================================================
LevelingCurveWindow::LevelingCurveWindow(const juce::String& title, std::function<void()> onCloseCallback)
    : DocumentWindow(title, juce::Colour(0xFF0A0E14), DocumentWindow::closeButton | DocumentWindow::maximiseButton),
      onClose(std::move(onCloseCallback))
{
    setUsingNativeTitleBar(true);
    setResizable(true, true);
    setResizeLimits(680, 340, 2400, 1400);
    setAlwaysOnTop(true);
}

void LevelingCurveWindow::closeButtonPressed()
{
    if (onClose)
        onClose();
}

LevelingCurveModalComponent::LevelingCurveModalComponent(SpaceweaveAudioProcessor& proc,
                                                         std::function<void()> onCloseCallback,
                                                         std::function<void()> onToggleDetachCallback)
    : processor(proc), onClose(std::move(onCloseCallback)), onToggleDetach(std::move(onToggleDetachCallback))
{
    setWantsKeyboardFocus(true);

    addAndMakeVisible(modeLiveBtn);
    addAndMakeVisible(modeReadBtn);
    addAndMakeVisible(barsBtn);
    addAndMakeVisible(smoothBtn);
    addAndMakeVisible(clearBtn);
    addAndMakeVisible(detachBtn);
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
    detachBtn.onClick = [this] { if (onToggleDetach) onToggleDetach(); };
    closeBtn.onClick  = [this] { if (onClose) onClose(); };

    syncControlStates();
    startTimerHz(30);
}

LevelingCurveModalComponent::~LevelingCurveModalComponent() { stopTimer(); }

void LevelingCurveModalComponent::setDetachedState(bool detached)
{
    detachBtn.setButtonText(detached ? "DOCK" : "DETACH");
    detachBtn.setToggleState(detached, juce::dontSendNotification);
}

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
    const juce::String modeStr = (tl.getMode() == TimelineCurveEngine::Mode::LiveWrite) ? "LIVE WRITE" : "READ / EDIT";
    g.drawText(juce::String::formatted("BAR %02d.%d (%d/%d)  |  %.1f BPM  |  ",
                                       currentBar, currentBeat, tl.getTimeSigNumerator(), tl.getTimeSigDenominator(), tl.getCurrentBpm())
               + modeStr,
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

    closeBtn.setBounds(topBar.removeFromRight(120.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    detachBtn.setBounds(topBar.removeFromRight(76.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    clearBtn.setBounds(topBar.removeFromRight(86.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    smoothBtn.setBounds(topBar.removeFromRight(74.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    barsBtn.setBounds(topBar.removeFromRight(70.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    modeReadBtn.setBounds(topBar.removeFromRight(88.0f).toNearestInt());
    topBar.removeFromRight(6.0f);
    modeLiveBtn.setBounds(topBar.removeFromRight(88.0f).toNearestInt());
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
    engineModeRaw = apvts.getRawParameterValue("engineMode");
    useIrStageRaw = apvts.getRawParameterValue("useIrStage");
    delaySyncRaw  = apvts.getRawParameterValue("delaySync");

    configureKnob(stageRoomSlider,  stageRoomLabel,  "STAGE ROOM",  false, "",    "stageRoom");
    configureKnob(roomHallSlider,   roomHallLabel,   "ROOM / HALL", false, "",    "roomHallBlend");
    configureKnob(hallDecaySlider,  hallDecayLabel,  "HALL DECAY",  true,  " s",  "hallDecay");
    configureKnob(riderDepthSlider, riderDepthLabel, "RIDER DEPTH", true,  "",    "riderDepth");

    configureKnob(preHpfSlider,   preHpfLabel,   "PRE-HPF",     false, " Hz", "preHpfHz");
    configureKnob(hiShelfSlider,  hiShelfLabel,  "HI-SHELF",    false, " dB", "hiShelfDb");
    configureKnob(deEssSlider,    deEssLabel,    "DE-ESS 6.8K", true,  "",    "deEssAmount");
    configureKnob(preDelaySlider, preDelayLabel, "PRE-DELAY",   false, " ms", "preDelayMs");
    configureKnob(deMudSlider,    deMudLabel,    "4B DE-MUD",   false, "",    "deMudAmount");
    configureKnob(leadDuckSlider, leadDuckLabel, "LEAD DUCK",   true,  "",    "leadDuck");
    configureKnob(wetMixSlider,   wetMixLabel,   "INSERT MIX",  false, "",    "wetMix");

    configureKnob(hfDampSlider,    hfDampLabel,    "HF DAMP",     false, "", "hallDamping");
    configureKnob(lfDecaySlider,   lfDecayLabel,   "LF DECAY",    false, "", "lfDamping");
    configureKnob(roomDepthSlider, roomDepthLabel, "STAGE DEPTH", false, "", "roomDepth");
    configureKnob(bloomDiffSlider, bloomDiffLabel, "BLOOM",       true,  "", "bloomDiff");
    configureKnob(widthSlider,     widthLabel,     "WIDTH",       false, "", "stereoWidth");
    configureKnob(delayMixSlider,  delayMixLabel,  "DELAY MIX",   true,  "", "delayMix");
    configureKnob(shimmerSlider,   shimmerLabel,   "SHIMMER",     true,  "", "shimmerAmount");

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

    hfDampAtt    = std::make_unique<SliderAttachment>(apvts, "hallDamping",   hfDampSlider);
    lfDecayAtt   = std::make_unique<SliderAttachment>(apvts, "lfDamping",     lfDecaySlider);
    roomDepthAtt = std::make_unique<SliderAttachment>(apvts, "roomDepth",     roomDepthSlider);
    bloomDiffAtt = std::make_unique<SliderAttachment>(apvts, "bloomDiff",     bloomDiffSlider);
    widthAtt     = std::make_unique<SliderAttachment>(apvts, "stereoWidth",   widthSlider);
    delayMixAtt  = std::make_unique<SliderAttachment>(apvts, "delayMix",      delayMixSlider);
    shimmerAtt   = std::make_unique<SliderAttachment>(apvts, "shimmerAmount", shimmerSlider);

    for (size_t i = 0; i < engineModeBtns.size(); ++i)
    {
        engineModeBtns[i].setClickingTogglesState(false);
        engineModeBtns[i].onClick = [this, idx = static_cast<int>(i)] { selectEngineMode(idx); };
        addAndMakeVisible(engineModeBtns[i]);
    }

    bayCondBtn.setClickingTogglesState(false);
    baySpaceBtn.setClickingTogglesState(false);
    bayCondBtn.onClick  = [this] { setBottomBayPage(0); };
    baySpaceBtn.onClick = [this] { setBottomBayPage(1); };
    loadIrBtn.onClick   = [this] { promptLoadStageIr(); };
    delaySyncBtn.onClick = [this] { cycleDelaySync(); };
    abToggleBtn.onClick = [this]
    {
        processor.toggleAB();
        abToggleBtn.setButtonText(processor.isSlotBActive() ? "B" : "A");
        abToggleBtn.setToggleState(processor.isSlotBActive(), juce::dontSendNotification);
        abCopyBtn.setButtonText(processor.isSlotBActive() ? "B>A" : "A>B");
        repaint();
    };
    abCopyBtn.onClick = [this] { processor.copyActiveToOtherSlot(); };
    savePresetBtn.onClick = [this] { promptSaveUserPreset(); };
    loadPresetBtn.onClick = [this] { promptLoadUserPreset(); };

    addAndMakeVisible(bayCondBtn);
    addAndMakeVisible(baySpaceBtn);
    addAndMakeVisible(loadIrBtn);
    addAndMakeVisible(irStageBtn);
    addAndMakeVisible(freezeBtn);
    addAndMakeVisible(delaySyncBtn);
    addAndMakeVisible(abToggleBtn);
    addAndMakeVisible(abCopyBtn);
    addAndMakeVisible(savePresetBtn);
    addAndMakeVisible(loadPresetBtn);
    irStageAtt = std::make_unique<ButtonAttachment>(apvts, "useIrStage", irStageBtn);
    freezeAtt  = std::make_unique<ButtonAttachment>(apvts, "freeze", freezeBtn);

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
    updateEngineModeButtonStates();
    updateDelaySyncButtonText();
    setBottomBayPage(0);

    // Call setSize after configuring all child knobs/labels so resized() applies final scaled fonts & layout
    setSize(static_cast<int>(kBaseWidth), static_cast<int>(kBaseHeight));
    startTimerHz(30);
}

SpaceweaveAudioProcessorEditor::~SpaceweaveAudioProcessorEditor()
{
    stopTimer();
    if (detachedGraphWindow != nullptr)
    {
        if (auto* c = detachedGraphWindow->getContentComponent())
            c->setLookAndFeel(nullptr);
        detachedGraphWindow.reset();
    }
    graphModal.reset();
    setLookAndFeel(nullptr);
}

void SpaceweaveAudioProcessorEditor::configureKnob(juce::Slider& slider, juce::Label& label,
                                                   const juce::String& title, bool goldAccent,
                                                   const juce::String& suffix, const juce::String& paramId)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xFFE2ECF6));
    if (suffix.isNotEmpty())
        slider.setTextValueSuffix(suffix);
    if (paramId.isNotEmpty())
    {
        if (auto* param = processor.getApvts().getParameter(paramId))
            slider.setDoubleClickReturnValue(true, static_cast<double>(param->convertFrom0to1(param->getDefaultValue())));
    }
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

    int activeEngine = 0;
    if (engineModeRaw != nullptr)
    {
        const float rawEng = engineModeRaw->load(std::memory_order_relaxed);
        activeEngine = std::isfinite(rawEng) ? juce::jlimit(0, 2, juce::roundToInt(rawEng)) : 0;
    }
    if (activeEngine != lastRenderedEngine)
    {
        lastRenderedEngine = activeEngine;
        updateEngineModeButtonStates();
        needsRepaint = true;
    }

    const bool irActive = (useIrStageRaw != nullptr && useIrStageRaw->load(std::memory_order_relaxed) >= 0.5f)
                          && processor.hasLoadedStageIr();
    if (irActive != lastRenderedIrActive)
    {
        lastRenderedIrActive = irActive;
        needsRepaint = true;
    }

    int curSync = 2;
    if (delaySyncRaw != nullptr)
    {
        const float rs = delaySyncRaw->load(std::memory_order_relaxed);
        curSync = std::isfinite(rs) ? juce::jlimit(0, 4, juce::roundToInt(rs)) : 2;
    }
    if (curSync != lastRenderedDelaySync)
    {
        lastRenderedDelaySync = curSync;
        updateDelaySyncButtonText();
    }

    const auto& t = processor.getTelemetry();
    const float inDb    = t.inputDb.load(std::memory_order_relaxed);
    const float outDb   = std::max(t.outLeftDb.load(std::memory_order_relaxed),
                                   t.outRightDb.load(std::memory_order_relaxed));
    const float deEssDb = t.deEssGrDb.load(std::memory_order_relaxed);
    const float deMudDb = std::min({ t.deMudGrDb[0].load(std::memory_order_relaxed),
                                     t.deMudGrDb[1].load(std::memory_order_relaxed),
                                     t.deMudGrDb[2].load(std::memory_order_relaxed),
                                     t.deMudGrDb[3].load(std::memory_order_relaxed) });
    const float rideDb  = t.rideDb.load(std::memory_order_relaxed);
    const float duckDb  = t.duckGrDb.load(std::memory_order_relaxed);

    if (activePresetIndex != lastRenderedPreset
        || std::abs(inDb - lastRenderedInDb) > 0.15f
        || std::abs(outDb - lastRenderedOutDb) > 0.15f
        || std::abs(deEssDb - lastRenderedDeEssDb) > 0.10f
        || std::abs(deMudDb - lastRenderedDeMudDb) > 0.10f
        || std::abs(rideDb - lastRenderedRideDb) > 0.10f
        || std::abs(duckDb - lastRenderedDuckDb) > 0.10f)
    {
        lastRenderedPreset = activePresetIndex;
        lastRenderedInDb = inDb;
        lastRenderedOutDb = outDb;
        lastRenderedDeEssDb = deEssDb;
        lastRenderedDeMudDb = deMudDb;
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

void SpaceweaveAudioProcessorEditor::selectEngineMode(int modeIndex)
{
    if (auto* param = processor.getApvts().getParameter("engineMode"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(juce::jlimit(0, 2, modeIndex))));
        param->endChangeGesture();
    }
    updateEngineModeButtonStates();
}

void SpaceweaveAudioProcessorEditor::updateEngineModeButtonStates()
{
    int activeEngine = 0;
    if (engineModeRaw != nullptr)
    {
        const float rawEng = engineModeRaw->load(std::memory_order_relaxed);
        activeEngine = std::isfinite(rawEng) ? juce::jlimit(0, 2, juce::roundToInt(rawEng)) : 0;
    }

    for (size_t i = 0; i < engineModeBtns.size(); ++i)
        engineModeBtns[i].setToggleState(static_cast<int>(i) == activeEngine, juce::dontSendNotification);
}

void SpaceweaveAudioProcessorEditor::setBottomBayPage(int pageIndex)
{
    bottomBayPage = juce::jlimit(0, 1, pageIndex);
    const bool showCond  = (bottomBayPage == 0);
    const bool showSpace = (bottomBayPage == 1);

    bayCondBtn.setToggleState(showCond, juce::dontSendNotification);
    baySpaceBtn.setToggleState(showSpace, juce::dontSendNotification);

    juce::Component* condComps[] = {
        &preHpfSlider, &hiShelfSlider, &deEssSlider, &preDelaySlider, &deMudSlider, &leadDuckSlider, &wetMixSlider,
        &preHpfLabel,  &hiShelfLabel,  &deEssLabel,  &preDelayLabel,  &deMudLabel,  &leadDuckLabel,  &wetMixLabel
    };
    juce::Component* spaceComps[] = {
        &hfDampSlider, &lfDecaySlider, &roomDepthSlider, &bloomDiffSlider, &widthSlider, &delayMixSlider, &shimmerSlider,
        &hfDampLabel,  &lfDecayLabel,  &roomDepthLabel,  &bloomDiffLabel,  &widthLabel,  &delayMixLabel,  &shimmerLabel
    };

    for (auto* c : condComps)  c->setVisible(showCond);
    for (auto* c : spaceComps) c->setVisible(showSpace);
    repaint();
}

void SpaceweaveAudioProcessorEditor::promptLoadStageIr()
{
    irFileChooser = std::make_unique<juce::FileChooser>("Select Scoring Stage Impulse Response (WAV / AIFF / FLAC)",
                                                        juce::File {},
                                                        "*.wav;*.aif;*.aiff;*.flac");
    juce::Component::SafePointer<SpaceweaveAudioProcessorEditor> safeThis(this);
    irFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                               [safeThis](const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        const auto file = fc.getResult();
        if (file.existsAsFile())
        {
            safeThis->processor.loadStageIrFile(file);
            safeThis->repaint();
        }
    });
}

void SpaceweaveAudioProcessorEditor::promptSaveUserPreset()
{
    presetFileChooser = std::make_unique<juce::FileChooser>("Save SPACEWEAVE Preset (.swpreset)",
                                                            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
                                                            "*.swpreset");
    juce::Component::SafePointer<SpaceweaveAudioProcessorEditor> safeThis(this);
    presetFileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                   | juce::FileBrowserComponent::warnAboutOverwriting,
                                   [safeThis](const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        auto file = fc.getResult();
        if (file != juce::File {})
        {
            if (!file.hasFileExtension(".swpreset"))
                file = file.withFileExtension(".swpreset");
            safeThis->processor.saveUserPreset(file);
        }
    });
}

void SpaceweaveAudioProcessorEditor::promptLoadUserPreset()
{
    presetFileChooser = std::make_unique<juce::FileChooser>("Load SPACEWEAVE Preset (.swpreset)",
                                                            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
                                                            "*.swpreset");
    juce::Component::SafePointer<SpaceweaveAudioProcessorEditor> safeThis(this);
    presetFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                   [safeThis](const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        const auto file = fc.getResult();
        if (file.existsAsFile())
        {
            safeThis->processor.loadUserPreset(file);
            safeThis->repaint();
        }
    });
}

void SpaceweaveAudioProcessorEditor::cycleDelaySync()
{
    if (auto* param = processor.getApvts().getParameter("delaySync"))
    {
        int cur = 2;
        if (delaySyncRaw != nullptr)
        {
            const float rs = delaySyncRaw->load(std::memory_order_relaxed);
            cur = std::isfinite(rs) ? juce::jlimit(0, 4, juce::roundToInt(rs)) : 2;
        }
        const int next = (cur + 1) % 5;
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(next)));
        param->endChangeGesture();
        updateDelaySyncButtonText();
    }
}

void SpaceweaveAudioProcessorEditor::updateDelaySyncButtonText()
{
    static constexpr const char* kSyncLabels[5] = { "1/16", "1/8", "1/8D", "1/4", "1/4D" };
    int cur = 2;
    if (delaySyncRaw != nullptr)
    {
        const float rs = delaySyncRaw->load(std::memory_order_relaxed);
        cur = std::isfinite(rs) ? juce::jlimit(0, 4, juce::roundToInt(rs)) : 2;
    }
    delaySyncBtn.setButtonText(kSyncLabels[cur]);
}

bool SpaceweaveAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".aif")
         || f.endsWithIgnoreCase(".aiff") || f.endsWithIgnoreCase(".flac")
         || f.endsWithIgnoreCase(".swpreset"))
            return true;
    }
    return false;
}

void SpaceweaveAudioProcessorEditor::fileDragEnter(const juce::StringArray&, int, int)
{
    isDraggingFile = true;
    repaint();
}

void SpaceweaveAudioProcessorEditor::fileDragExit(const juce::StringArray&)
{
    isDraggingFile = false;
    repaint();
}

void SpaceweaveAudioProcessorEditor::filesDropped(const juce::StringArray& files, int, int)
{
    isDraggingFile = false;
    for (const auto& f : files)
    {
        juce::File file(f);
        if (!file.existsAsFile())
            continue;
        if (f.endsWithIgnoreCase(".swpreset"))
        {
            processor.loadUserPreset(file);
            break;
        }
        if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".aif")
         || f.endsWithIgnoreCase(".aiff") || f.endsWithIgnoreCase(".flac"))
        {
            processor.loadStageIrFile(file);
            break;
        }
    }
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
    if (detachedGraphWindow != nullptr)
    {
        detachedGraphWindow->toFront(true);
        return;
    }

    if (graphModal == nullptr)
    {
        juce::Component::SafePointer<SpaceweaveAudioProcessorEditor> safeThis(this);
        graphModal = std::make_unique<LevelingCurveModalComponent>(
            processor,
            [safeThis]
            {
                juce::MessageManager::callAsync([safeThis]
                {
                    if (safeThis != nullptr)
                        safeThis->closeGraphModal();
                });
            },
            [safeThis]
            {
                juce::MessageManager::callAsync([safeThis]
                {
                    if (safeThis != nullptr)
                        safeThis->toggleGraphDetached();
                });
            });
        graphModal->setDetachedState(false);
        addAndMakeVisible(*graphModal);
        graphModal->setBounds(getLocalBounds());
        graphModal->grabKeyboardFocus();
    }
}

void SpaceweaveAudioProcessorEditor::toggleGraphDetached()
{
    juce::Component::SafePointer<SpaceweaveAudioProcessorEditor> safeThis(this);

    if (detachedGraphWindow != nullptr)
    {
        // Re-dock back into the main plugin editor
        auto* content = dynamic_cast<LevelingCurveModalComponent*>(detachedGraphWindow->getContentComponent());
        if (content != nullptr)
        {
            detachedGraphWindow->clearContentComponent();
            // Create a fresh docked modal sharing the same live TimelineCurveEngine state
            detachedGraphWindow.reset();
            openGraphModal();
        }
        else
        {
            detachedGraphWindow.reset();
        }
        return;
    }

    // Detach into a resizable, always-on-top floating OS window
    graphModal.reset();
    detachedGraphWindow = std::make_unique<LevelingCurveWindow>(
        "SPACEWEAVE — Leveling History & Curve Editor",
        [safeThis]
        {
            juce::MessageManager::callAsync([safeThis]
            {
                if (safeThis != nullptr)
                    safeThis->closeGraphModal();
            });
        });

    auto* floatingGraph = new LevelingCurveModalComponent(
        processor,
        [safeThis]
        {
            juce::MessageManager::callAsync([safeThis]
            {
                if (safeThis != nullptr)
                    safeThis->closeGraphModal();
            });
        },
        [safeThis]
        {
            juce::MessageManager::callAsync([safeThis]
            {
                if (safeThis != nullptr)
                    safeThis->toggleGraphDetached();
            });
        });
    floatingGraph->setLookAndFeel(&lnf);
    floatingGraph->setDetachedState(true);
    floatingGraph->setSize(960, 460);

    detachedGraphWindow->setContentOwned(floatingGraph, true);
    detachedGraphWindow->centreAroundComponent(this, 960, 460);
    detachedGraphWindow->setVisible(true);
    detachedGraphWindow->toFront(true);
    repaint();
}

void SpaceweaveAudioProcessorEditor::closeGraphModal()
{
    if (detachedGraphWindow != nullptr)
    {
        if (auto* c = detachedGraphWindow->getContentComponent())
            c->setLookAndFeel(nullptr);
        detachedGraphWindow.reset();
    }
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
    g.setFont(juce::FontOptions(10.0f * sy, juce::Font::bold));
    g.drawText("STAGE + HALL & EMOTION RIDER", S(164, 18, 248, 18), juce::Justification::left);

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

    // Live Stereo IR Waveform Overlay when Custom IR Stage is active
    const bool irActive = (useIrStageRaw != nullptr && useIrStageRaw->load(std::memory_order_relaxed) >= 0.5f)
                          && processor.hasLoadedStageIr();
    if (irActive)
    {
        const auto& irPrev = processor.getConvolutionStage().getPreview();
        g.setColour(juce::Colour(0xC8070B12));
        g.fillRoundedRectangle(viewport, 7.0f);

        if (irPrev.valid)
        {
            const auto waveRect = viewport.reduced(22.0f * sx, 48.0f * sy);
            const float midY = waveRect.getCentreY();
            const float halfH = waveRect.getHeight() * 0.46f;

            // Subtle reference gridlines
            g.setColour(juce::Colours::white.withAlpha(0.08f));
            g.drawHorizontalLine(juce::roundToInt(midY), waveRect.getX(), waveRect.getRight());
            g.drawHorizontalLine(juce::roundToInt(midY - halfH * 0.5f), waveRect.getX(), waveRect.getRight());
            g.drawHorizontalLine(juce::roundToInt(midY + halfH * 0.5f), waveRect.getX(), waveRect.getRight());

            juce::Path pathL, fillL, pathR, fillR;
            constexpr size_t kBins = spaceweave::ConvolutionStageEngine::kPreviewBins;
            for (size_t b = 0; b < kBins; ++b)
            {
                const float x = waveRect.getX() + (static_cast<float>(b) / static_cast<float>(kBins - 1)) * waveRect.getWidth();
                const float yL = midY - irPrev.peaksL[b] * halfH;
                const float yR = midY + irPrev.peaksR[b] * halfH;
                if (b == 0)
                {
                    pathL.startNewSubPath(x, yL);
                    fillL.startNewSubPath(x, midY);
                    fillL.lineTo(x, yL);
                    pathR.startNewSubPath(x, yR);
                    fillR.startNewSubPath(x, midY);
                    fillR.lineTo(x, yR);
                }
                else
                {
                    pathL.lineTo(x, yL);
                    fillL.lineTo(x, yL);
                    pathR.lineTo(x, yR);
                    fillR.lineTo(x, yR);
                }
            }
            fillL.lineTo(waveRect.getRight(), midY);
            fillL.closeSubPath();
            fillR.lineTo(waveRect.getRight(), midY);
            fillR.closeSubPath();

            g.setColour(juce::Colour(0xFF38BDF8).withAlpha(0.24f));
            g.fillPath(fillL);
            g.setColour(juce::Colour(0xFF38BDF8));
            g.strokePath(pathL, juce::PathStrokeType(1.8f));

            g.setColour(juce::Colour(0xFFF5B942).withAlpha(0.22f));
            g.fillPath(fillR);
            g.setColour(juce::Colour(0xFFF5B942));
            g.strokePath(pathR, juce::PathStrokeType(1.8f));

            // Bottom-center IR info pill
            const juce::String irBadge = "CUSTOM IR: " + irPrev.name
                                       + juce::String::formatted("   |   %.2f s   |   %.1f kHz",
                                                                 irPrev.durationSec,
                                                                 irPrev.sampleRate * 0.001);
            const auto pillRect = juce::Rectangle<float>(viewport.getX() + 62.0f * sx, viewport.getBottom() - 34.0f * sy,
                                                         viewport.getWidth() - 124.0f * sx, 22.0f * sy);
            g.setColour(juce::Colour(0xDD0B111A));
            g.fillRoundedRectangle(pillRect, 4.0f);
            g.setColour(juce::Colour(0xFF38BDF8).withAlpha(0.55f));
            g.drawRoundedRectangle(pillRect, 4.0f, 1.0f);
            g.setColour(juce::Colour(0xFFE2ECF6));
            g.setFont(juce::FontOptions(10.0f * sy, juce::Font::bold));
            g.drawText(irBadge, pillRect, juce::Justification::centred);
        }
    }

    // Glowing Drag-and-Drop target frame when dragging IR or .swpreset over editor
    if (isDraggingFile)
    {
        g.setColour(juce::Colour(0xCC06101B));
        g.fillRoundedRectangle(viewport, 7.0f);
        g.setColour(juce::Colour(0xFF38BDF8));
        g.drawRoundedRectangle(viewport.reduced(4.0f), 6.0f, 2.5f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(15.0f * sy, juce::Font::bold));
        g.drawText("DROP .WAV / .AIFF / .FLAC IR OR .SWPRESET HERE", viewport, juce::Justification::centred);
    }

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
    const juce::String hud = processor.getProgramName(activePresetIndex)
                           + juce::String::formatted("   |   IN %+.1f   |   DE-ESS %.1f   |   RIDE %+.1f   |   DUCK %.1f dB",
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
    const juce::String bayTitle = (bottomBayPage == 0)
        ? "SIGNAL CONDITIONING: PRE-HPF  ->  HI-SHELF  ->  DE-ESS (6.8K)  ->  PRE-DELAY  ->  4B DE-MUD  ->  LEAD DUCK"
        : ("SPACE & CREATIVE FX: HF/LF DAMPING  ->  STAGE DEPTH  ->  BLOOM  ->  WIDTH  ->  SYNC DELAY  ->  SHIMMER"
           + (processor.hasLoadedStageIr() ? ("   [IR: " + processor.getLoadedStageIrName() + "]") : juce::String()));
    g.drawText(bayTitle,
               juce::Rectangle<float>(strip.getX() + 14.0f * sx, strip.getY() + 8.0f * sy,
                                      strip.getWidth() - 390.0f * sx, 16.0f * sy),
               juce::Justification::left);

    // Live Conditioning Activity Micro-LEDs on Page 0 (De-Ess, 4B De-Mud, Lead Duck)
    if (bottomBayPage == 0)
    {
        auto drawActivityLed = [&](float xBase, float grDb, juce::Colour col)
        {
            const float intensity = juce::jlimit(0.0f, 1.0f, std::abs(grDb) / 6.0f);
            const float lx = xBase * sx;
            const float ly = 481.0f * sy;
            const float lr = 3.2f * std::min(sx, sy);
            if (intensity > 0.04f)
            {
                g.setColour(col.withAlpha(0.28f * intensity));
                g.fillEllipse(lx - lr * 1.9f, ly - lr * 1.9f, lr * 3.8f, lr * 3.8f);
            }
            g.setColour(col.withAlpha(0.18f + 0.82f * intensity));
            g.fillEllipse(lx - lr, ly - lr, lr * 2.0f, lr * 2.0f);
        };
        const float deMudMax = std::min({ t.deMudGrDb[0].load(std::memory_order_relaxed),
                                          t.deMudGrDb[1].load(std::memory_order_relaxed),
                                          t.deMudGrDb[2].load(std::memory_order_relaxed),
                                          t.deMudGrDb[3].load(std::memory_order_relaxed) });
        drawActivityLed(28.0f + 2.0f * 148.0f + 118.0f, t.deEssGrDb.load(std::memory_order_relaxed), juce::Colour(0xFFF5B942));
        drawActivityLed(28.0f + 4.0f * 148.0f + 118.0f, deMudMax,                                    juce::Colour(0xFF38BDF8));
        drawActivityLed(28.0f + 5.0f * 148.0f + 118.0f, t.duckGrDb.load(std::memory_order_relaxed),  juce::Colour(0xFFF5B942));
    }
}

void SpaceweaveAudioProcessorEditor::resized()
{
    const float sx = static_cast<float>(getWidth()) / kBaseWidth;
    const float sy = static_cast<float>(getHeight()) / kBaseHeight;
    auto R = [&](float x, float y, float w, float h) -> juce::Rectangle<int>
    {
        return juce::Rectangle<float>(x * sx, y * sy, w * sx, h * sy).toNearestInt();
    };

    // Top bar controls (3-way Engine Selector + IR Loader + Bus/Bypass/Graph)
    for (size_t i = 0; i < engineModeBtns.size(); ++i)
        engineModeBtns[i].setBounds(R(418.0f + static_cast<float>(i) * 58.0f, 14.0f, 54.0f, 26.0f));
    loadIrBtn.setBounds(R(600, 14, 68, 26));
    irStageBtn.setBounds(R(672, 14, 78, 26));
    wetBusBtn.setBounds(R(758, 14, 112, 26));
    bypassBtn.setBounds(R(874, 14, 72, 26));
    openGraphBtn.setBounds(R(950, 12, 112, 30));

    // Bottom bay controls (Freeze, Delay Sync, Conditioning / Space & FX tabs)
    freezeBtn.setBounds(R(686, 452, 70, 20));
    delaySyncBtn.setBounds(R(760, 452, 62, 20));
    bayCondBtn.setBounds(R(828, 452, 110, 20));
    baySpaceBtn.setBounds(R(942, 452, 110, 20));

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

    // Viewport preset steppers + A/B Compare & User Preset Save/Load
    prevPresetBtn.setBounds(R(196, 336, 34, 26));
    abToggleBtn.setBounds(R(236, 336, 32, 26));
    abCopyBtn.setBounds(R(272, 336, 40, 26));
    savePresetBtn.setBounds(R(652, 336, 44, 26));
    loadPresetBtn.setBounds(R(700, 336, 44, 26));
    nextPresetBtn.setBounds(R(750, 336, 34, 26));

    // 6-Cue Emotion Rider buttons
    const float cueStartX = 192.0f;
    const float cueW = 136.0f;
    const float cueGap = 8.0f;
    for (size_t i = 0; i < emotionCueBtns.size(); ++i)
        emotionCueBtns[i].setBounds(R(cueStartX + static_cast<float>(i) * (cueW + cueGap), 396.0f, cueW, 28.0f));

    // Bottom 7-knob conditioning & space/FX strips (shared coordinates, toggled by bottomBayPage)
    juce::Slider* stripSliders[] = { &preHpfSlider, &hiShelfSlider, &deEssSlider, &preDelaySlider, &deMudSlider, &leadDuckSlider, &wetMixSlider };
    juce::Label*  stripLabels[]  = { &preHpfLabel,  &hiShelfLabel,  &deEssLabel,  &preDelayLabel,  &deMudLabel,  &leadDuckLabel,  &wetMixLabel };
    juce::Slider* spaceSliders[] = { &hfDampSlider, &lfDecaySlider, &roomDepthSlider, &bloomDiffSlider, &widthSlider, &delayMixSlider, &shimmerSlider };
    juce::Label*  spaceLabels[]  = { &hfDampLabel,  &lfDecayLabel,  &roomDepthLabel,  &bloomDiffLabel,  &widthLabel,  &delayMixLabel,  &shimmerLabel };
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
        const auto lblRect = R(startX + fi * stepX, 474.0f, 136.0f, 16.0f);
        const auto sldRect = R(startX + fi * stepX + 16.0f, 490.0f, 104.0f, 104.0f);

        stripLabels[i]->setFont(stripFont);
        stripLabels[i]->setBounds(lblRect);
        stripSliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, tbW, tbH);
        stripSliders[i]->setBounds(sldRect);

        spaceLabels[i]->setFont(stripFont);
        spaceLabels[i]->setBounds(lblRect);
        spaceSliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, tbW, tbH);
        spaceSliders[i]->setBounds(sldRect);
    }

    if (graphModal != nullptr)
        graphModal->setBounds(getLocalBounds());
}
