#pragma once

#include "Parameters.h"
#include "Settings/PluginSettings.h"
#include "DSP/VocalChain.h"
#include "AI/VocalAnalyzer.h"
#include "AI/AIMixClient.h"
#include "Presets/PresetManager.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <map>
#include <mutex>

class VoxCraftAudioProcessor : public juce::AudioProcessor,
                               private juce::Timer,
                               private juce::AsyncUpdater
{
public:
    VoxCraftAudioProcessor();
    ~VoxCraftAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VoxCraft AI"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    const juce::AudioProcessorValueTreeState& getAPVTS() const noexcept { return apvts; }

    voxcraft::dsp::VocalChain& getVocalChain() noexcept { return vocalChain; }
    const voxcraft::dsp::VocalChain& getVocalChain() const noexcept { return vocalChain; }

    voxcraft::ai::VocalAnalyzer& getVocalAnalyzer() noexcept { return vocalAnalyzer; }
    const voxcraft::ai::VocalAnalyzer& getVocalAnalyzer() const noexcept { return vocalAnalyzer; }

    voxcraft::ai::AIMixClient& getAIClient() noexcept { return aiClient; }
    voxcraft::presets::PresetManager& getPresetManager() noexcept { return presetManager; }

    voxcraft::settings::PluginSettings& getPluginSettings() noexcept { return pluginSettings; }
    const voxcraft::settings::PluginSettings& getPluginSettings() const noexcept { return pluginSettings; }
    void applyPluginSettings(const voxcraft::settings::PluginSettingsData& newSettings);

    // Smooth parameter animation (used when AI updates knobs!)
    void applyParameterChangesSmoothly(const std::map<juce::String, float>& changes,
                                       const juce::String& undoDesc);
    void applyPreset(const voxcraft::presets::Preset& preset, bool recordUndo = true);

    bool undoLastChange(juce::String& outDesc);
    bool redoLastChange(juce::String& outDesc);

    // A/B state comparison
    void toggleAB();
    void copyActiveToOtherSlot();
    bool isSlotBActive() const noexcept { return slotBActive; }

    juce::String getCurrentPresetName() const;
    void setCurrentPresetName(const juce::String& name);
    void setTemporaryAIPresetName(const juce::String& name);
    bool isTemporaryAIPreset() const;

    // Voice DNA, Dedicated 5s Auto-Key Scan & Post-Recording Auto-Gain actions
    bool applyDetectedKeyToTune();
    void startAutoKeyScan(float durationSec = 5.0f);
    void cancelAutoKeyScan();
    bool applyAutoKeyResultToTune();
    void startAutoGainCalibration();
    void cancelAutoGainCalibration();
    voxcraft::dsp::AutoGainReport finalizeAutoGainCalibration();
    void resetAutoGainCalibration();

    double getLastHostBpm() const noexcept { return lastHostBpm.load(std::memory_order_relaxed); }
    float getCurrentLatencyMs() const noexcept;
    void syncLatencyImmediate() noexcept;

private:
    void timerCallback() override;
    void handleAsyncUpdate() override;
    void finishActiveGlidesAndStop() noexcept;
    voxcraft::dsp::ChainParams readChainParams() const noexcept;
    void scheduleLatencyUpdateIfNeeded(int newLatencySamples) noexcept;
    void setBoolParamImmediate(const char* id, bool val);
    void setChoiceParamImmediate(const char* id, int choiceIdx);

    juce::AudioProcessorValueTreeState apvts;
    voxcraft::settings::PluginSettings pluginSettings;
    voxcraft::dsp::VocalChain vocalChain;
    voxcraft::ai::VocalAnalyzer vocalAnalyzer;
    voxcraft::ai::AIMixClient aiClient;
    voxcraft::presets::PresetManager presetManager;

    std::atomic<double> lastHostBpm { 120.0 };
    std::atomic<double> preparedSampleRate { 48000.0 };
    std::atomic<int> lastLatencySamples { -1 };
    std::atomic<int> pendingLatencySamples { -1 };

    // Smooth parameter glide state (message thread)
    struct GlideItem
    {
        juce::String paramId;
        float startVal = 0.0f;
        float targetVal = 0.0f;
        bool isFloat = true;
    };
    std::vector<GlideItem> activeGlides;
    int glideStep = 0;
    static constexpr int kGlideTotalSteps = 18; // ~300 ms at 60 Hz

    // A/B Slots
    std::map<juce::String, float> slotAState;
    std::map<juce::String, float> slotBState;
    bool slotBActive = false;

    mutable std::mutex metaMutex;
    juce::String currentPresetName { "Default Strip" };
    bool temporaryAIPreset = false;
    int currentProgramIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxCraftAudioProcessor)
};
