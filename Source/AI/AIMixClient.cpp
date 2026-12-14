#include "AIMixClient.h"
#include <juce_events/juce_events.h>

namespace voxcraft::ai
{

AIMixClient::AIMixClient()
{
    loadConfig();
}

AIMixClient::~AIMixClient()
{
    cancelPending();
}

void AIMixClient::cancelPending()
{
    cancelRequested.store(true, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(workerMutex);
    if (workerThread.joinable())
        workerThread.join();
    busy.store(false, std::memory_order_relaxed);
}

juce::File AIMixClient::getConfigFile()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("VoxCraftAudio")
                   .getChildFile("VoxCraftAI");
    dir.createDirectory();
    return dir.getChildFile("ai_config.json");
}

void AIMixClient::loadConfig()
{
    std::lock_guard<std::mutex> lock(configMutex);
    auto f = getConfigFile();
    if (! f.existsAsFile())
        return;

    juce::var parsed;
    if (juce::JSON::parse(f.loadFileAsString(), parsed).wasOk() && parsed.isObject())
    {
        if (auto* obj = parsed.getDynamicObject())
        {
            const int provInt = static_cast<int>(obj->getProperty("provider"));
            config.provider = static_cast<AIProvider>(std::clamp(provInt, 0, 5));
            config.apiKey = obj->getProperty("apiKey").toString();
            config.model  = obj->getProperty("model").toString();
            config.customEndpointUrl = obj->getProperty("customEndpointUrl").toString();
            if (obj->hasProperty("fallbackToOfflineOnError"))
                config.fallbackToOfflineOnError = static_cast<bool>(obj->getProperty("fallbackToOfflineOnError"));
        }
    }
}

void AIMixClient::saveConfig(const AIConfig& newConfig)
{
    {
        std::lock_guard<std::mutex> lock(configMutex);
        config = newConfig;
    }

    auto* obj = new juce::DynamicObject();
    obj->setProperty("provider", static_cast<int>(newConfig.provider));
    obj->setProperty("apiKey", newConfig.apiKey);
    obj->setProperty("model", newConfig.model);
    obj->setProperty("customEndpointUrl", newConfig.customEndpointUrl);
    obj->setProperty("fallbackToOfflineOnError", newConfig.fallbackToOfflineOnError);

    getConfigFile().replaceWithText(juce::JSON::toString(juce::var(obj), true));
}

AIConfig AIMixClient::getConfig() const
{
    std::lock_guard<std::mutex> lock(configMutex);
    return config;
}

void AIMixClient::clearHistory()
{
    std::lock_guard<std::mutex> lock(historyMutex);
    recentHistory.clear();
}

void AIMixClient::recordHistoryTurn(const juce::String& prompt, const juce::String& reply)
{
    std::lock_guard<std::mutex> lock(historyMutex);
    recentHistory.push_back({ prompt.trim(), reply.trim() });
    while (recentHistory.size() > 4)
        recentHistory.erase(recentHistory.begin());
}

void AIMixClient::requestMixAsync(const juce::String& userPrompt,
                                  const VocalProfile& profile,
                                  const juce::AudioProcessorValueTreeState& apvts,
                                  std::function<void(AIMixResult)> onComplete)
{
    if (userPrompt.trim().isEmpty())
        return;

    // Join any previous finished thread before spawning a new one
    cancelPending();

    const AIConfig cfgSnapshot = getConfig();
    const AIProvider effProvider = cfgSnapshot.resolveEffectiveProvider();

    std::vector<ConversationTurn> histSnap;
    {
        std::lock_guard<std::mutex> hLock(historyMutex);
        histSnap = recentHistory;
    }

    // Snapshot prompts on caller thread before spinning off background thread
    const juce::String sysPrompt = MixPromptBuilder::buildSystemPrompt();
    const juce::String usrPrompt = MixPromptBuilder::buildUserPrompt(userPrompt, profile, apvts, histSnap);

    // Precompute smart offline result as instant baseline / fallback
    AIMixResult offlineResult = LocalMixEngine::process(userPrompt, profile, apvts);

    if (effProvider == AIProvider::OfflineOnly)
    {
        if (offlineResult.success)
            recordHistoryTurn(userPrompt, offlineResult.replyText);

        if (onComplete)
            juce::MessageManager::callAsync([cb = std::move(onComplete), r = std::move(offlineResult)]() mutable
            {
                cb(std::move(r));
            });
        return;
    }

    cancelRequested.store(false, std::memory_order_relaxed);
    busy.store(true, std::memory_order_relaxed);

    std::lock_guard<std::mutex> lock(workerMutex);
    workerThread = std::thread([this, cfgSnapshot, effProvider, sysPrompt, usrPrompt, userPrompt,
                                offlineFallback = std::move(offlineResult),
                                cb = std::move(onComplete)]() mutable
    {
        AIMixResult result = executeCloudRequest(cfgSnapshot, effProvider, sysPrompt, usrPrompt, cancelRequested);

        if (result.success && result.suggestedPresetName.isEmpty())
            result.suggestedPresetName = MixPromptBuilder::buildPromptPresetName(userPrompt);

        if (! result.success && cfgSnapshot.fallbackToOfflineOnError && ! cancelRequested.load(std::memory_order_relaxed))
        {
            const juce::String cloudErr = result.errorMessage;
            result = std::move(offlineFallback);
            result.replyText << " (Fallback offline: " << cloudErr << ")";
        }

        if (result.success)
            recordHistoryTurn(userPrompt, result.replyText);

        busy.store(false, std::memory_order_relaxed);

        if (! cancelRequested.load(std::memory_order_relaxed) && cb)
        {
            juce::MessageManager::callAsync([fn = std::move(cb), r = std::move(result)]() mutable
            {
                fn(std::move(r));
            });
        }
    });
}

juce::String AIMixClient::postJson(const juce::String& urlStr,
                                   const juce::String& headers,
                                   const juce::String& bodyJson,
                                   int& outHttpStatus,
                                   const std::atomic<bool>& cancelFlag)
{
    outHttpStatus = 0;
    if (cancelFlag.load(std::memory_order_relaxed))
        return {};

    juce::URL url(urlStr);
    url = url.withPOSTData(bodyJson);

    juce::StringPairArray responseHeaders;
    auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inPostData)
                       .withExtraHeaders(headers)
                       .withConnectionTimeoutMs(18000)
                       .withResponseHeaders(&responseHeaders)
                       .withStatusCode(&outHttpStatus)
                       .withNumRedirectsToFollow(3);

    auto stream = url.createInputStream(options);
    if (stream == nullptr || cancelFlag.load(std::memory_order_relaxed))
        return {};

    return stream->readEntireStreamAsString();
}

AIMixResult AIMixClient::executeCloudRequest(const AIConfig& cfg,
                                             AIProvider effProvider,
                                             const juce::String& systemPrompt,
                                             const juce::String& userPrompt,
                                             const std::atomic<bool>& cancelFlag)
{
    AIMixResult failRes;
    failRes.success = false;
    failRes.usedCloud = true;

    const juce::String apiKey = cfg.resolveApiKey(effProvider);
    const juce::String model  = cfg.model.trim().isNotEmpty()
                                    ? cfg.model.trim()
                                    : cfg.getDefaultModelForProvider(effProvider);

    if (effProvider != AIProvider::CustomProxy && apiKey.isEmpty())
    {
        failRes.errorMessage = "API Key not configured.";
        return failRes;
    }

    int status = 0;
    juce::String rawBody;

    if (effProvider == AIProvider::OpenAI || effProvider == AIProvider::CustomProxy)
    {
        const bool isCustom = (effProvider == AIProvider::CustomProxy);
        const juce::String endpoint = isCustom && cfg.customEndpointUrl.trim().isNotEmpty()
            ? cfg.customEndpointUrl.trim()
            : "https://api.openai.com/v1/chat/completions";

        // If hitting our Cloudflare Worker proxy directly, send clean proxy payload
        const bool isWorkerProxy = isCustom && endpoint.contains("/api/mix");
        juce::String requestJson;

        if (isWorkerProxy)
        {
            auto* root = new juce::DynamicObject();
            root->setProperty("systemPrompt", systemPrompt);
            root->setProperty("userPrompt", userPrompt);
            root->setProperty("schema", MixPromptBuilder::buildRootSchema(true));
            requestJson = juce::JSON::toString(juce::var(root), false);
        }
        else
        {
            auto* sysMsg = new juce::DynamicObject();
            sysMsg->setProperty("role", "system");
            sysMsg->setProperty("content", systemPrompt);

            auto* usrMsg = new juce::DynamicObject();
            usrMsg->setProperty("role", "user");
            usrMsg->setProperty("content", userPrompt);

            juce::Array<juce::var> msgs;
            msgs.add(juce::var(sysMsg));
            msgs.add(juce::var(usrMsg));

            auto* jsonSchemaWrap = new juce::DynamicObject();
            jsonSchemaWrap->setProperty("name", "voxcraft_mix_update");
            jsonSchemaWrap->setProperty("strict", true);
            jsonSchemaWrap->setProperty("schema", MixPromptBuilder::buildRootSchema(true));

            auto* respFormat = new juce::DynamicObject();
            respFormat->setProperty("type", "json_schema");
            respFormat->setProperty("json_schema", juce::var(jsonSchemaWrap));

            auto* body = new juce::DynamicObject();
            body->setProperty("model", model);
            body->setProperty("temperature", 0.25);
            body->setProperty("messages", msgs);
            body->setProperty("response_format", juce::var(respFormat));

            requestJson = juce::JSON::toString(juce::var(body), false);
        }

        juce::String headers = "Content-Type: application/json\r\n";
        if (apiKey.isNotEmpty())
            headers << "Authorization: Bearer " << apiKey << "\r\n";

        rawBody = postJson(endpoint, headers, requestJson, status, cancelFlag);
        if (status < 200 || status >= 300 || rawBody.isEmpty())
        {
            failRes.errorMessage = "HTTP " + juce::String(status) + (rawBody.isNotEmpty() ? ": " + rawBody.substring(0, 140) : " connection failed");
            return failRes;
        }

        juce::var parsed;
        if (juce::JSON::parse(rawBody, parsed).wasOk() && parsed.isObject())
        {
            if (auto* rootObj = parsed.getDynamicObject())
            {
                // Proxy may return direct {reply, parameters}
                if (rootObj->hasProperty("parameters"))
                    return MixPromptBuilder::parseAndSanitizeJson(rawBody, isCustom ? "Custom AI Proxy" : ("OpenAI " + model));

                auto choices = rootObj->getProperty("choices");
                if (choices.isArray() && choices.size() > 0)
                {
                    auto content = choices[0].getProperty("message", {}).getProperty("content", "").toString();
                    return MixPromptBuilder::parseAndSanitizeJson(content, isCustom ? "Custom Endpoint" : ("OpenAI " + model));
                }
            }
        }
        failRes.errorMessage = "Unexpected response format from OpenAI endpoint.";
        return failRes;
    }

    if (effProvider == AIProvider::Gemini)
    {
        const juce::String endpoint = "https://generativelanguage.googleapis.com/v1beta/models/"
            + juce::URL::addEscapeChars(model, false) + ":generateContent";

        auto* sysPart = new juce::DynamicObject();
        sysPart->setProperty("text", systemPrompt);
        juce::Array<juce::var> sysParts;
        sysParts.add(juce::var(sysPart));
        auto* sysInst = new juce::DynamicObject();
        sysInst->setProperty("parts", sysParts);

        auto* usrPart = new juce::DynamicObject();
        usrPart->setProperty("text", userPrompt);
        juce::Array<juce::var> usrParts;
        usrParts.add(juce::var(usrPart));
        auto* usrContent = new juce::DynamicObject();
        usrContent->setProperty("role", "user");
        usrContent->setProperty("parts", usrParts);

        juce::Array<juce::var> contents;
        contents.add(juce::var(usrContent));

        auto* genCfg = new juce::DynamicObject();
        genCfg->setProperty("temperature", 0.25);
        genCfg->setProperty("responseMimeType", "application/json");
        genCfg->setProperty("responseSchema", MixPromptBuilder::buildRootSchema(false));

        auto* body = new juce::DynamicObject();
        body->setProperty("systemInstruction", juce::var(sysInst));
        body->setProperty("contents", contents);
        body->setProperty("generationConfig", juce::var(genCfg));

        juce::String headers;
        headers << "Content-Type: application/json\r\n"
                << "x-goog-api-key: " << apiKey << "\r\n";

        const juce::String requestJson = juce::JSON::toString(juce::var(body), false);
        rawBody = postJson(endpoint, headers, requestJson, status, cancelFlag);
        if (status < 200 || status >= 300 || rawBody.isEmpty())
        {
            failRes.errorMessage = "Gemini HTTP " + juce::String(status);
            return failRes;
        }

        juce::var parsed;
        if (juce::JSON::parse(rawBody, parsed).wasOk() && parsed.isObject())
        {
            auto cands = parsed.getProperty("candidates", {});
            if (cands.isArray() && cands.size() > 0)
            {
                auto parts = cands[0].getProperty("content", {}).getProperty("parts", {});
                if (parts.isArray() && parts.size() > 0)
                {
                    auto text = parts[0].getProperty("text", "").toString();
                    return MixPromptBuilder::parseAndSanitizeJson(text, "Gemini " + model);
                }
            }
        }
        failRes.errorMessage = "Unexpected Gemini response.";
        return failRes;
    }

    if (effProvider == AIProvider::Claude)
    {
        const juce::String endpoint = "https://api.anthropic.com/v1/messages";

        auto* msg = new juce::DynamicObject();
        msg->setProperty("role", "user");
        msg->setProperty("content", userPrompt);
        juce::Array<juce::var> msgs;
        msgs.add(juce::var(msg));

        auto* tool = new juce::DynamicObject();
        tool->setProperty("name", "apply_vocal_mix");
        tool->setProperty("description", "Apply vocal mixing parameter updates and return short reply.");
        tool->setProperty("input_schema", MixPromptBuilder::buildRootSchema(false));
        juce::Array<juce::var> tools;
        tools.add(juce::var(tool));

        auto* toolChoice = new juce::DynamicObject();
        toolChoice->setProperty("type", "tool");
        toolChoice->setProperty("name", "apply_vocal_mix");

        auto* body = new juce::DynamicObject();
        body->setProperty("model", model);
        body->setProperty("max_tokens", 1200);
        body->setProperty("temperature", 0.25);
        body->setProperty("system", systemPrompt);
        body->setProperty("messages", msgs);
        body->setProperty("tools", tools);
        body->setProperty("tool_choice", juce::var(toolChoice));

        juce::String headers;
        headers << "Content-Type: application/json\r\n"
                << "x-api-key: " << apiKey << "\r\n"
                << "anthropic-version: 2023-06-01\r\n";

        rawBody = postJson(endpoint, headers, juce::JSON::toString(juce::var(body), false), status, cancelFlag);
        if (status < 200 || status >= 300 || rawBody.isEmpty())
        {
            failRes.errorMessage = "Claude HTTP " + juce::String(status);
            return failRes;
        }

        juce::var parsed;
        if (juce::JSON::parse(rawBody, parsed).wasOk() && parsed.isObject())
        {
            auto content = parsed.getProperty("content", {});
            if (content.isArray())
            {
                for (int i = 0; i < content.size(); ++i)
                {
                    if (content[i].getProperty("type", "").toString() == "tool_use")
                    {
                        auto inputVar = content[i].getProperty("input", {});
                        return MixPromptBuilder::parseAndSanitizeJson(juce::JSON::toString(inputVar, false), "Claude " + model);
                    }
                }
            }
        }
        failRes.errorMessage = "Unexpected Claude response.";
        return failRes;
    }

    failRes.errorMessage = "Unsupported AI provider.";
    return failRes;
}

} // namespace voxcraft::ai
