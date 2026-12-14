#pragma once

#include "AIMixClient.h"
#include "../Settings/PluginSettings.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class VoxCraftAudioProcessor;

namespace voxcraft::ai
{

struct SpeechResult
{
    bool success = false;
    juce::String transcript;
    juce::String engineLabel;
    juce::String errorMessage;
};

class SpeechRecognizer final : private juce::AudioIODeviceCallback
{
public:
    static constexpr int kTargetSampleRate = 16000;
    static constexpr int kMaxRecordSamples = kTargetSampleRate * 14;

    SpeechRecognizer() = default;
    ~SpeechRecognizer() override;

    // Starts capturing voice cleanly (100% lazy; zero device access until user clicks TALK)
    void startListening(VoxCraftAudioProcessor& proc,
                        const voxcraft::settings::PluginSettingsData& settings);

    // Stops capture and runs Cloud (Gemini/OpenAI) or OS Offline speech-to-text asynchronously
    void stopAndTranscribeAsync(const AIConfig& aiCfg,
                                const voxcraft::settings::PluginSettingsData& settings,
                                std::function<void(SpeechResult)> onComplete);

    void cancel();

    bool isListening() const noexcept { return listening.load(std::memory_order_relaxed); }
    bool isTranscribing() const noexcept { return transcribing.load(std::memory_order_relaxed); }
    float getLiveLevel() const noexcept { return liveMicPeak.load(std::memory_order_relaxed); }

    // Encodes 16kHz float mono PCM to standard 44-byte RIFF/WAVE 16-bit PCM block
    static juce::MemoryBlock encodeWav16k(const std::vector<float>& mono16k);

private:
    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    void closeSystemMic();

    static SpeechResult transcribeWithGemini(const AIConfig& aiCfg,
                                             const voxcraft::settings::PluginSettingsData& settings,
                                             const juce::MemoryBlock& wavData,
                                             const std::atomic<bool>& cancelFlag);
    static SpeechResult transcribeWithOpenAI(const AIConfig& aiCfg,
                                             const voxcraft::settings::PluginSettingsData& settings,
                                             const juce::MemoryBlock& wavData,
                                             const std::atomic<bool>& cancelFlag);
    static SpeechResult transcribeOfflineOS(const voxcraft::settings::PluginSettingsData& settings,
                                            const juce::MemoryBlock& wavData,
                                            const std::atomic<bool>& cancelFlag);

    VoxCraftAudioProcessor* activeProcessor = nullptr;

    std::unique_ptr<juce::AudioDeviceManager> deviceManager;
    double micDeviceSampleRate = 48000.0;
    double micResamplePhase = 0.0;
    float micLpState = 0.0f;
    float micPrevSample = 0.0f;

    std::mutex micMutex;
    std::vector<float> micRing16k;
    float micPeak = 0.0f;
    std::atomic<float> liveMicPeak { 0.0f };

    std::atomic<bool> listening    { false };
    std::atomic<bool> transcribing { false };
    std::atomic<bool> cancelFlag   { false };
    std::mutex workerMutex;
    std::thread workerThread;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpeechRecognizer)
};

} // namespace voxcraft::ai
