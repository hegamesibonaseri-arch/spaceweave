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
    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;
    void drawButtonText(juce::Graphics& g, juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;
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
    void syncControlStates();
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
    void updateEmotionCueButtonStates();
    juce::Image getCutawayImageForPreset(int index) const;
    void configureKnob(juce::Slider& slider, juce::Label& label, const juce::String& title, bool goldAccent = false);
    void drawLedMeter(juce::Graphics& g, juce::Rectangle<float> bounds, float db, const juce::String& caption);

    SpaceweaveAudioProcessor& processor;
    SpaceweaveLookAndFeel lnf;

    int activePresetIndex = 0;
    juce::Image currentCutawayImage;
    juce::Image previousCutawayImage;
    float cutawayCrossfade = 1.0f;
    int lastRenderedCue = -1;
    int lastRenderedPreset = -1;
    float lastRenderedInDb = -999.0f;
    float lastRenderedOutDb = -999.0f;
    float lastRenderedDeEssDb = -999.0f;
    float lastRenderedRideDb = -999.0f;
    float lastRenderedDuckDb = -999.0f;
    std::atomic<float>* emotionCueRaw = nullptr;

    // 4 Flanking Primary Knobs
    juce::Slider stageRoomSlider, roomHallSlider, hallDecaySlider, riderDepthSlider;
    juce::Label  stageRoomLabel,  roomHallLabel,  hallDecayLabel,  riderDepthLabel;

    // 7 Conditioning & Mix Strip Knobs (Full APVTS Parity)
    juce::Slider preHpfSlider, hiShelfSlider, deEssSlider, preDelaySlider, deMudSlider, leadDuckSlider, wetMixSlider;
    juce::Label  preHpfLabel,  hiShelfLabel,  deEssLabel,  preDelayLabel,  deMudLabel,  leadDuckLabel,  wetMixLabel;

    std::unique_ptr<SliderAttachment> stageRoomAtt, roomHallAtt, hallDecayAtt, riderDepthAtt;
    std::unique_ptr<SliderAttachment> preHpfAtt, hiShelfAtt, deEssAtt, preDelayAtt, deMudAtt, leadDuckAtt, wetMixAtt;

    // 6 Emotion Cue Selector Buttons
    std::array<juce::TextButton, 6> emotionCueBtns {{
        juce::TextButton("INTIMATE"),
        juce::TextButton("TENSION"),
        juce::TextButton("WARMTH"),
        juce::TextButton("LIFT"),
        juce::TextButton("SWELL"),
        juce::TextButton("ETHEREAL")
    }};

    juce::TextButton prevPresetBtn { "<" };
    juce::TextButton nextPresetBtn { ">" };
    juce::ToggleButton wetBusBtn   { "100% WET BUS" };
    juce::ToggleButton bypassBtn   { "BYPASS" };
    juce::TextButton openGraphBtn  { "OPEN GRAPH" };

    std::unique_ptr<ButtonAttachment> wetBusAtt, bypassAtt;
    std::unique_ptr<LevelingCurveModalComponent> graphModal;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpaceweaveAudioProcessorEditor)
};
