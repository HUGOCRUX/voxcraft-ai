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
    juce::TextButton abBtn, copyAbBtn, undoBtn, redoBtn, settingsBtn;

    // Inline save-preset bar
    juce::TextEditor saveNameEdit;
    juce::TextButton saveConfirmBtn, saveCancelBtn;
    bool showingSaveBar = false;

    // Global I/O & Mix knobs
    voxcraft::ui::LabeledKnob inKnob, mixKnob, outKnob;
    float inPeakDisplay = 0.0f;
    float outPeakDisplay = 0.0f;

    // Main Workspace
    voxcraft::ui::BuddyPanelComponent buddyPanel;
    voxcraft::ui::ModuleRackComponent moduleRack;
    voxcraft::ui::SettingsOverlay settingsOverlay;

    juce::Rectangle<int> metersBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxCraftAudioProcessorEditor)
};
