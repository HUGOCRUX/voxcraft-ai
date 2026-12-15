#pragma once

#include "PluginProcessor.h"
#include "AI/SpeechRecognizer.h"
#include "Settings/Localization.h"
#include "UI/VoxCraftLookAndFeel.h"
#include "UI/MascotCapsuleComponent.h"
#include "UI/ModulePanels.h"
#include "UI/PresetBrowserOverlay.h"
#include "UI/SettingsOverlay.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

// Custom 3D domed hardware TALK dictation button with vector mic glyph & pulsing soundwave aura
class TalkHardwareButton : public juce::Component
{
public:
    explicit TalkHardwareButton(std::function<void()> onPressed)
        : clickCb(std::move(onPressed))
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setStates(bool isListening, bool isBusy, float micLvl, float phaseVal)
    {
        listening = isListening;
        transcribing = isBusy;
        level = micLvl;
        animPhase = phaseVal;
        repaint();
    }

    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override  { hovered = false; repaint(); }
    void mouseDown(const juce::MouseEvent&) override
    {
        if (clickCb) clickCb();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = voxcraft::ui::currentTheme();
        auto area = getLocalBounds().toFloat();
        auto lblArea = area.removeFromBottom(15.0f);

        const float diam = std::min(area.getWidth(), area.getHeight()) - 6.0f;
        const float r = diam * 0.5f;
        const float cx = area.getCentreX();
        const float cy = area.getCentreY();

        if (listening || transcribing)
        {
            const float pulse = r + 3.0f + 5.0f * std::sin(animPhase * 2.2f) + level * 8.0f;
            const auto pulseCol = listening ? th.talkBg : th.accentSpace;
            g.setColour(pulseCol.withAlpha(0.28f));
            g.fillEllipse(cx - pulse, cy - pulse, pulse * 2.0f, pulse * 2.0f);
            g.setColour(pulseCol.withAlpha(0.55f));
            g.drawEllipse(cx - pulse * 1.15f, cy - pulse * 1.15f, pulse * 2.30f, pulse * 2.30f, 1.3f);
        }

        // Cast shadow & recessed collar
        g.setColour(juce::Colours::black.withAlpha(0.42f));
        g.fillEllipse(cx - r - 1.0f, cy - r + 2.8f, (r + 1.0f) * 2.0f, (r + 1.0f) * 2.0f);

        g.setColour(th.bezelDark.darker(0.35f));
        g.fillEllipse(cx - r - 2.5f, cy - r - 2.5f, (r + 2.5f) * 2.0f, (r + 2.5f) * 2.0f);

        const auto baseCol = transcribing ? th.accentSpace
                                          : (listening ? th.talkBg.brighter(0.22f)
                                                       : (hovered ? th.talkBg.brighter(0.11f) : th.talkBg));
        juce::ColourGradient btnG(baseCol.brighter(0.30f), cx - r * 0.4f, cy - r,
                                  baseCol.darker(0.36f), cx + r * 0.4f, cy + r, false);
        g.setGradientFill(btnG);
        g.fillEllipse(cx - r, cy - r, diam, diam);

        g.setColour(juce::Colours::white.withAlpha(0.38f));
        g.drawEllipse(cx - r + 1.5f, cy - r + 1.5f, diam - 3.0f, diam - 3.0f, 1.5f);

        // Vector Microphone Glyph
        const float mw = r * 0.44f;
        const float mh = r * 0.68f;
        g.setColour(juce::Colours::white);
        g.fillRoundedRectangle(cx - mw * 0.5f, cy - mh * 0.65f, mw, mh, mw * 0.48f);

        juce::Path cup;
        cup.addCentredArc(cx, cy - mh * 0.12f, mw * 0.85f, mh * 0.52f, 0.0f, 1.5707f, 4.71238f, true);
        g.strokePath(cup, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine(cx, cy + mh * 0.36f, cx, cy + mh * 0.65f, 2.2f);
        g.drawLine(cx - mw * 0.55f, cy + mh * 0.65f, cx + mw * 0.55f, cy + mh * 0.65f, 2.2f);

        g.setColour(listening ? th.talkBg : th.hwTextMain);
        g.setFont(voxcraft::ui::makeFont(10.0f, true));
        const juce::String txt = listening
            ? voxcraft::i18n::tr(voxcraft::i18n::StrId::talkListening)
            : (transcribing ? voxcraft::i18n::tr(voxcraft::i18n::StrId::talkThinking)
                            : voxcraft::i18n::tr(voxcraft::i18n::StrId::talkBtn));
        g.drawText(txt, lblArea, juce::Justification::centred, true);
    }

private:
    std::function<void()> clickCb;
    bool hovered = false;
    bool listening = false;
    bool transcribing = false;
    float level = 0.0f;
    float animPhase = 0.0f;
};

class VoxCraftAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::Timer
{
public:
    explicit VoxCraftAudioProcessorEditor(VoxCraftAudioProcessor&);
    ~VoxCraftAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;

    void selectMonitorTab(int idx);
    void applyThemeIndex(int idx);
    void applyLanguageIndex(int langIdx);
    void openPresetBrowser() { presetBrowser.openBrowser(); }
    void closePresetBrowser() { presetBrowser.closeBrowser(); }
    bool isPresetBrowserVisible() const noexcept { return presetBrowser.isVisible(); }

private:
    struct MagicBolt
    {
        juce::Point<float> from;
        juce::Point<float> to;
        float life = 0.0f;
        float maxLife = 0.40f;
        uint32_t seed = 1;
        juce::Colour colour;
    };

    void timerCallback() override;
    void updateTimerRate();
    void syncTooltipsFromSettings();
    void stepFactoryPreset(int delta);
    void showSavePresetBar(bool show);
    void refreshHeaderState();
    void refreshLocalizedStrings();
    void refreshBendButtons();
    void updateContextualConsoleVisibility();
    void layoutContextualConsole(juce::Rectangle<int> centerArea);
    void handleTalkClicked();
    void applyWindowSizeFromSettings();
    void spawnMagicBoltToComponent(juce::Component& target, bool forceBypassCooldown = false);
    void spawnMagicBoltToPoint(juce::Point<float> destPoint, bool forceBypassCooldown = false);
    static void enableModuleIfOff(juce::AudioProcessorValueTreeState& apvts, const char* paramId);

    VoxCraftAudioProcessor& audioProcessor;
    voxcraft::ui::VoxCraftLookAndFeel lookAndFeel;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;
    voxcraft::ai::SpeechRecognizer talkRecognizer;

    // Clean Top Hardware Bezel controls
    juce::TextButton guideBtn, prevPresetBtn, presetMenuBtn, favPresetBtn, nextPresetBtn, savePresetBtn;
    juce::TextButton undoBtn, redoBtn;

    // Inline save-preset bar
    juce::TextEditor saveNameEdit;
    juce::TextButton saveConfirmBtn, saveCancelBtn;
    bool showingSaveBar = false;
    bool showingGuideModal = false;

    // Unclipped 3D Mini Hardware Dials (IN / PAN / MIX / OUT) + clickable clip meters
    voxcraft::ui::MiniHardwareKnob inKnob, panKnob, mixKnob, outKnob;
    float inPeakL = 0.0f, inPeakR = 0.0f;
    float outPeakL = 0.0f, outPeakR = 0.0f;
    bool inClipped = false, outClipped = false;

    // Center Hero Stage (Recessed CRT Bezel + 3D VoxBot Capsule)
    voxcraft::ui::MonitorStageComponent monitorStage;
    voxcraft::ui::MascotCapsuleComponent mascotCapsule;

    // Bottom Console Left & Right Hardware Pods
    TalkHardwareButton talkButton;
    juce::TextButton bypassBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;

    // Contextual Bottom Hardware Console Views (all attached permanently, toggled per active tab)
    // Tab 0 / 7 / 8 (Home / DNA / Settings): 5 big Macro 3D knobs
    voxcraft::ui::LabeledKnob macroTune, macroClarity, macroComp, macroReverb, macroDelay;
    // Tab 1 (Tune): Retune hero knob + Bend octave buttons + 4 Vertical Tactile Faders
    voxcraft::ui::LabeledKnob tuneSpeedHw;
    juce::TextButton bendDownBtn, bendOffBtn, bendUpBtn;
    voxcraft::ui::VerticalTactileFader tuneDetuneFader, tuneFormantFader, tuneBendMixFader, tuneMixFader;
    // Tab 2 (Cleanup): 4 Hardware Knobs
    voxcraft::ui::LabeledKnob cleanDeessHw, cleanFocusHw, cleanGateThrHw, cleanGateAmtHw;
    // Tab 3 (Tone): 5 Hardware Knobs
    voxcraft::ui::LabeledKnob toneLowCutHw, toneLowHw, toneMidHw, toneHighHw, toneAirHw;
    // Tab 4 (Dynamics): 4 Hardware Knobs
    voxcraft::ui::LabeledKnob dynCompHw, dynGlueHw, dynTapeHw, dynExciterHw;
    // Tab 5 (Space): Reverb/Delay knobs + Twin Vertical Rev/Del Ducking Faders
    voxcraft::ui::LabeledKnob spaceRevHw, spaceRevTimeHw, spaceDelHw;
    voxcraft::ui::VerticalTactileFader spaceRevDuckFader, spaceDelDuckFader;
    // Tab 6 (FX): FX1/FX2 Amount Hardware Knobs + +SPACE Keycaps
    voxcraft::ui::LabeledKnob fx1AmtHw, fx2AmtHw;
    juce::TextButton fx1PostBtn, fx2PostBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fx1PostAtt, fx2PostAtt;

    voxcraft::ui::PresetBrowserOverlay presetBrowser;
    voxcraft::ui::SettingsOverlay settingsOverlay;

    juce::Rectangle<int> monitorBezelBounds, crtInnerBounds;
    juce::Rectangle<int> metersBounds;
    juce::Rectangle<int> bottomConsoleBounds;
    juce::Rectangle<int> leftHandleBounds, rightHandleBounds;

    std::vector<MagicBolt> activeBolts;
    double lastBoltSpawnMs = 0.0;
    uint32_t boltSeedCounter = 101u;

    bool lastBypassState = false;
    int lastEngineMode = -1;
    int lastRecMuteMode = -1;
    float lastShownLatencyMs = -1.0f;
    int lastBendChoice = -1;
    int currentTimerHz = 60;
    voxcraft::ai::AutoKeyState lastAutoKeyState = voxcraft::ai::AutoKeyState::Idle;
    float animPhase = 0.0f;
    float presetSplashTimer = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxCraftAudioProcessorEditor)
};
