#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <array>
#include <functional>
#include <memory>
#include "PluginProcessor.h"
#include "TimelineCurveEngine.h"

class SpaceweaveLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SpaceweaveLookAndFeel();
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override;
};

class LevelingCurveModalComponent : public juce::Component,
                                   private juce::Timer
{
public:
    LevelingCurveModalComponent(SpaceweaveAudioProcessor& proc, std::function<void()> onCloseCallback);
    ~LevelingCurveModalComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    void timerCallback() override;
    juce::Rectangle<float> getPlotBounds() const;
    void sculptAtPoint(juce::Point<float> pt, bool isNewStroke);
    void smoothCurveBins();
    void clearCurveBins();

    SpaceweaveAudioProcessor& processor;
    std::function<void()> onClose;

    juce::TextButton modeLiveBtn { "LIVE WRITE" };
    juce::TextButton modeReadBtn { "READ / EDIT" };
    juce::TextButton barsBtn     { "8 BARS" };
    juce::TextButton smoothBtn   { "SMOOTH" };
    juce::TextButton clearBtn    { "CLEAR 0 dB" };
    juce::TextButton closeBtn    { "CLOSE / RETURN" };

    int lastSculptBin = -1;
    float lastSculptDb = 0.0f;
};

class SpaceweaveAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    enum class ViewportMode { Stage = 0, EqMud = 1, Rider = 2 };

    explicit SpaceweaveAudioProcessorEditor(SpaceweaveAudioProcessor&);
    ~SpaceweaveAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void openGraphModal();
    void closeGraphModal();
    void selectPreset(int newIndex);
    void selectEmotionCue(int cueIndex);
    void setViewportMode(ViewportMode mode);
    void updateControlOwnershipStates();
    juce::Image getCutawayImageForPreset(int index) const;
    void configureKnob(juce::Slider& slider, juce::Label& label, const juce::String& title, bool goldAccent = false);
    void drawLedMeter(juce::Graphics& g, juce::Rectangle<float> bounds, float db, const juce::String& caption);
    void drawViewportOverlay(juce::Graphics& g, juce::Rectangle<float> viewport, float sx, float sy);

    SpaceweaveAudioProcessor& processor;
    SpaceweaveLookAndFeel lnf;

    int activePresetIndex = 0;
    ViewportMode viewportMode = ViewportMode::Stage;
    juce::Image currentCutawayImage;
    juce::Image previousCutawayImage;
    float cutawayCrossfade = 1.0f;
    int lastRenderedCue = -1;
    int lastRenderedPreset = -1;
    float lastRenderedInDb = -999.0f;
    float lastRenderedOutDb = -999.0f;

    juce::Slider stageRoomSlider, roomHallSlider, hallDecaySlider, riderDepthSlider;
    juce::Label  stageRoomLabel,  roomHallLabel,  hallDecayLabel,  riderDepthLabel;

    juce::Slider preHpfSlider, hiShelfSlider, deEssSlider, preDelaySlider;
    juce::Label  preHpfLabel,  hiShelfLabel,  deEssLabel,  preDelayLabel;

    juce::Slider hallDampSlider, hallModSlider, stereoWidthSlider;
    juce::Label  hallDampLabel,  hallModLabel,  stereoWidthLabel;

    juce::Slider deMudSlider, leadDuckSlider, wetMixSlider, erToHallSlider;
    juce::Label  deMudLabel,  leadDuckLabel,  wetMixLabel,  erToHallLabel;

    std::unique_ptr<SliderAttachment> stageRoomAtt, roomHallAtt, hallDecayAtt, riderDepthAtt;
    std::unique_ptr<SliderAttachment> preHpfAtt, hiShelfAtt, deEssAtt, preDelayAtt;
    std::unique_ptr<SliderAttachment> hallDampAtt, hallModAtt, stereoWidthAtt;
    std::unique_ptr<SliderAttachment> deMudAtt, leadDuckAtt, wetMixAtt, erToHallAtt;

    std::array<juce::TextButton, 6> emotionCueBtns {{
        juce::TextButton("INTIMATE"),
        juce::TextButton("TENSION"),
        juce::TextButton("WARMTH"),
        juce::TextButton("LIFT"),
        juce::TextButton("SWELL"),
        juce::TextButton("ETHEREAL")
    }};

    juce::TextButton vpStageBtn { "STAGE" };
    juce::TextButton vpEqMudBtn { "EQ+MUD" };
    juce::TextButton vpRiderBtn { "RIDER" };

    juce::TextButton prevPresetBtn { "<" };
    juce::TextButton nextPresetBtn { ">" };
    juce::ToggleButton hallLockBtn   { "HALL LOCK" };
    juce::ToggleButton wetBusBtn     { "100% WET BUS" };
    juce::ToggleButton bypassBtn     { "BYPASS" };
    juce::TextButton openGraphBtn    { "OPEN GRAPH" };

    std::unique_ptr<ButtonAttachment> hallLockAtt, wetBusAtt, bypassAtt;
    std::unique_ptr<LevelingCurveModalComponent> graphModal;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpaceweaveAudioProcessorEditor)
};
