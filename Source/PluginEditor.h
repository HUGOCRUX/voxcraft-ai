#pragma once

#include "PluginProcessor.h"
#include "UI/VoxCraftLookAndFeel.h"
#include "UI/BuddyPanelComponent.h"
#include "UI/ModulePanels.h"
#include "UI/SettingsOverlay.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

class VoxCraftAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::Timer
{
public:
    explicit VoxCraftAudioProcessorEditor(VoxCraftAudioProcessor&);
    ~VoxCraftAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showPresetMenu();
    void showSavePresetBar(bool show);
    void refreshHeaderState();

    VoxCraftAudioProcessor& audioProcessor;
    voxcraft::ui::VoxCraftLookAndFeel lookAndFeel;

    // Header bar controls
    juce::Label brandTitle, brandSub;
    juce::TextButton presetMenuBtn, savePresetBtn;
    juce::TextButton bypassBtn, autoGainBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt, autoGainAtt;

    juce::TextButton abBtn, copyAbBtn, undoBtn, redoBtn, settingsBtn;

    // Inline save-preset bar
    juce::TextEditor saveNameEdit;
    juce::TextButton saveConfirmBtn, saveCancelBtn;
    bool showingSaveBar = false;

    // Global I/O, Pan & Mix knobs
    voxcraft::ui::LabeledKnob inKnob, panKnob, mixKnob, outKnob;
    float inPeakL = 0.0f, inPeakR = 0.0f;
    float outPeakL = 0.0f, outPeakR = 0.0f;
    float inPeakHoldL = 0.0f, outPeakHoldR = 0.0f;
    bool lastBypassState = false;
    bool lastAutoGainState = true;

    // Main Workspace
    voxcraft::ui::BuddyPanelComponent buddyPanel;
    voxcraft::ui::ModuleRackComponent moduleRack;
    voxcraft::ui::SettingsOverlay settingsOverlay;

    juce::Rectangle<int> brandLogoBounds;
    juce::Rectangle<int> metersBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxCraftAudioProcessorEditor)
};
