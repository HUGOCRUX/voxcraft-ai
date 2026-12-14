#pragma once

#include "LocalMixEngine.h"
#include "MixPromptBuilder.h"
#include "VocalAnalyzer.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

namespace voxcraft::ai
{

enum class AIProvider
{
    Auto = 0,       // Uses Cloud if API key present, else Offline Smart Engine
    OpenAI = 1,     // OpenAI Responses/Chat Completions (gpt-4.1-mini / gpt-4.1)
    Gemini = 2,     // Google Gemini REST API (gemini-2.5-flash)
    Claude = 3,     // Anthropic Messages API (claude-sonnet-4-6 / claude-haiku-4-5)
    CustomProxy = 4,// Cloudflare Worker / OpenAI-compatible custom endpoint
    OfflineOnly = 5 // Force built-in LocalMixEngine
};

struct AIConfig
{
    AIProvider provider = AIProvider::Auto;
    juce::String apiKey;
    juce::String model;
    juce::String customEndpointUrl;
    bool fallbackToOfflineOnError = true;

    juce::String getDefaultModelForProvider(AIProvider p) const
    {
        switch (p)
        {
            case AIProvider::OpenAI:      return "gpt-4.1-mini";
            case AIProvider::Gemini:      return "gemini-2.5-flash";
            case AIProvider::Claude:      return "claude-sonnet-4-6";
            case AIProvider::CustomProxy: return "gpt-4.1-mini";
            default:                      return "gpt-4.1-mini";
        }
    }

    AIProvider resolveEffectiveProvider() const
    {
        if (provider == AIProvider::OfflineOnly)
            return AIProvider::OfflineOnly;

        if (provider == AIProvider::Auto)
        {
            if (customEndpointUrl.trim().isNotEmpty())
                return AIProvider::CustomProxy;
            if (apiKey.trim().isNotEmpty())
            {
                const auto k = apiKey.trim();
                if (k.startsWith("AIza")) return AIProvider::Gemini;
                if (k.startsWith("sk-ant-")) return AIProvider::Claude;
                return AIProvider::OpenAI;
            }
            if (getEnvApiKey(AIProvider::OpenAI).isNotEmpty()) return AIProvider::OpenAI;
            if (getEnvApiKey(AIProvider::Gemini).isNotEmpty()) return AIProvider::Gemini;
            if (getEnvApiKey(AIProvider::Claude).isNotEmpty()) return AIProvider::Claude;
            return AIProvider::OfflineOnly;
        }
        return provider;
    }

    juce::String resolveApiKey(AIProvider eff) const
    {
        if (apiKey.trim().isNotEmpty())
            return apiKey.trim();
        return getEnvApiKey(eff);
    }

    static juce::String getEnvApiKey(AIProvider eff)
    {
        switch (eff)
        {
            case AIProvider::OpenAI:
                return juce::SystemStats::getEnvironmentVariable("OPENAI_API_KEY", "");
            case AIProvider::Gemini:
                return juce::SystemStats::getEnvironmentVariable("GEMINI_API_KEY", "");
            case AIProvider::Claude:
                return juce::SystemStats::getEnvironmentVariable("ANTHROPIC_API_KEY", "");
            case AIProvider::CustomProxy:
                return juce::SystemStats::getEnvironmentVariable("VOXCRAFT_PROXY_KEY", "");
            default:
                return {};
        }
    }
};

class AIMixClient
{
public:
    AIMixClient();
    ~AIMixClient();

    void loadConfig();
    void saveConfig(const AIConfig& newConfig);
    AIConfig getConfig() const;

    bool isBusy() const noexcept { return busy.load(std::memory_order_relaxed); }

    void cancelPending();
    void clearHistory();

    void requestMixAsync(const juce::String& userPrompt,
                         const VocalProfile& profile,
                         const juce::AudioProcessorValueTreeState& apvts,
                         std::function<void(AIMixResult)> onComplete);

    // Synchronous call helper (used in tests / custom verification)
    static AIMixResult executeCloudRequest(const AIConfig& cfg,
                                           AIProvider effProvider,
                                           const juce::String& systemPrompt,
                                           const juce::String& userPrompt,
                                           const std::atomic<bool>& cancelFlag);

private:
    static juce::File getConfigFile();
    static juce::String postJson(const juce::String& urlStr,
                                 const juce::String& headers,
                                 const juce::String& bodyJson,
                                 int& outHttpStatus,
                                 const std::atomic<bool>& cancelFlag);

    void recordHistoryTurn(const juce::String& prompt, const juce::String& reply);

    mutable std::mutex configMutex;
    AIConfig config;

    mutable std::mutex historyMutex;
    std::vector<ConversationTurn> recentHistory;

    std::atomic<bool> busy { false };
    std::atomic<bool> cancelRequested { false };
    std::mutex workerMutex;
    std::thread workerThread;
};

} // namespace voxcraft::ai
