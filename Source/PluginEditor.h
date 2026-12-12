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
    LevelingCurveModalComponent(SpaceweaveAudioProcessor& proc,
                                std::function<void()> onCloseCallback,
                                std::function<void()> onToggleDetachCallback = {});
    ~LevelingCurveModalComponent() override;

    void setDetachedState(bool detached);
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
    std::function<void()> onToggleDetach;

    juce::TextButton modeLiveBtn { "LIVE WRITE" };
    juce::TextButton modeReadBtn { "READ / EDIT" };
    juce::TextButton barsBtn     { "8 BARS" };
    juce::TextButton smoothBtn   { "SMOOTH" };
    juce::TextButton clearBtn    { "CLEAR 0 dB" };
    juce::TextButton detachBtn   { "DETACH" };
    juce::TextButton closeBtn    { "CLOSE / RETURN" };

    int lastSculptBin = -1;
    float lastSculptDb = 0.0f;
};

class LevelingCurveWindow : public juce::DocumentWindow
{
public:
    LevelingCurveWindow(const juce::String& title, std::function<void()> onCloseCallback);
    void closeButtonPressed() override;

private:
    std::function<void()> onClose;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LevelingCurveWindow)
};

class SpaceweaveAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      public juce::FileDragAndDropTarget,
                                      private juce::Timer
{
public:
    explicit SpaceweaveAudioProcessorEditor(SpaceweaveAudioProcessor&);
    ~SpaceweaveAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void openGraphModal();
    void closeGraphModal();
    void toggleGraphDetached();
    void selectPreset(int newIndex);
    void selectEmotionCue(int cueIndex);
    void selectEngineMode(int modeIndex);
    void setBottomBayPage(int pageIndex);
    void updateEmotionCueButtonStates();
    void updateEngineModeButtonStates();
    void promptLoadStageIr();
    void promptSaveUserPreset();
    void promptLoadUserPreset();
    void cycleDelaySync();
    void updateDelaySyncButtonText();
    juce::Image getCutawayImageForPreset(int index) const;
    void configureKnob(juce::Slider& slider, juce::Label& label, const juce::String& title,
                       bool goldAccent = false, const juce::String& suffix = {}, const juce::String& paramId = {});
    void drawLedMeter(juce::Graphics& g, juce::Rectangle<float> bounds, float db, const juce::String& caption);

    SpaceweaveAudioProcessor& processor;
    SpaceweaveLookAndFeel lnf;

    int activePresetIndex = 0;
    juce::Image currentCutawayImage;
    juce::Image previousCutawayImage;
    float cutawayCrossfade = 1.0f;
    int lastRenderedCue = -1;
    int lastRenderedEngine = -1;
    int lastRenderedPreset = -1;
    bool lastRenderedIrActive = false;
    bool isDraggingFile = false;
    int lastRenderedDelaySync = -1;
    int bottomBayPage = 0; // 0 = Signal Conditioning, 1 = Space & FX
    float lastRenderedInDb = -999.0f;
    float lastRenderedOutDb = -999.0f;
    float lastRenderedDeEssDb = -999.0f;
    float lastRenderedDeMudDb = -999.0f;
    float lastRenderedRideDb = -999.0f;
    float lastRenderedDuckDb = -999.0f;
    std::atomic<float>* emotionCueRaw = nullptr;
    std::atomic<float>* engineModeRaw = nullptr;
    std::atomic<float>* useIrStageRaw = nullptr;
    std::atomic<float>* delaySyncRaw  = nullptr;

    // 4 Flanking Primary Knobs
    juce::Slider stageRoomSlider, roomHallSlider, hallDecaySlider, riderDepthSlider;
    juce::Label  stageRoomLabel,  roomHallLabel,  hallDecayLabel,  riderDepthLabel;

    // 7 Conditioning & Mix Strip Knobs (Bottom Bay Page 0)
    juce::Slider preHpfSlider, hiShelfSlider, deEssSlider, preDelaySlider, deMudSlider, leadDuckSlider, wetMixSlider;
    juce::Label  preHpfLabel,  hiShelfLabel,  deEssLabel,  preDelayLabel,  deMudLabel,  leadDuckLabel,  wetMixLabel;

    // 7 Space & Creative FX Knobs (Bottom Bay Page 1)
    juce::Slider hfDampSlider, lfDecaySlider, roomDepthSlider, bloomDiffSlider, widthSlider, delayMixSlider, shimmerSlider;
    juce::Label  hfDampLabel,  lfDecayLabel,  roomDepthLabel,  bloomDiffLabel,  widthLabel,  delayMixLabel,  shimmerLabel;

    std::unique_ptr<SliderAttachment> stageRoomAtt, roomHallAtt, hallDecayAtt, riderDepthAtt;
    std::unique_ptr<SliderAttachment> preHpfAtt, hiShelfAtt, deEssAtt, preDelayAtt, deMudAtt, leadDuckAtt, wetMixAtt;
    std::unique_ptr<SliderAttachment> hfDampAtt, lfDecayAtt, roomDepthAtt, bloomDiffAtt, widthAtt, delayMixAtt, shimmerAtt;

    // 3-Way Layer 2 Engine Selector (Hall / Plate / Bloom)
    std::array<juce::TextButton, 3> engineModeBtns {{
        juce::TextButton("HALL"),
        juce::TextButton("PLATE"),
        juce::TextButton("BLOOM")
    }};

    // Bottom Bay Page Switcher, Convolution IR, A/B, User Presets, Freeze & Delay Sync
    juce::TextButton bayCondBtn   { "CONDITIONING" };
    juce::TextButton baySpaceBtn  { "SPACE & FX" };
    juce::TextButton loadIrBtn    { "LOAD IR" };
    juce::ToggleButton irStageBtn { "IR STAGE" };
    juce::ToggleButton freezeBtn  { "FREEZE" };
    juce::TextButton delaySyncBtn { "1/8D" };
    juce::TextButton abToggleBtn  { "A" };
    juce::TextButton abCopyBtn    { "A>B" };
    juce::TextButton savePresetBtn { "SAVE" };
    juce::TextButton loadPresetBtn { "LOAD" };
    std::unique_ptr<juce::FileChooser> irFileChooser;
    std::unique_ptr<juce::FileChooser> presetFileChooser;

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

    std::unique_ptr<ButtonAttachment> wetBusAtt, bypassAtt, irStageAtt, freezeAtt;
    std::unique_ptr<LevelingCurveModalComponent> graphModal;
    std::unique_ptr<LevelingCurveWindow> detachedGraphWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpaceweaveAudioProcessorEditor)
};
