#include "SpeechRecognizer.h"
#include "../PluginProcessor.h"
#include <juce_events/juce_events.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace voxcraft::ai
{

namespace
{
void writeLe32(uint8_t* dst, uint32_t v) noexcept
{
    dst[0] = static_cast<uint8_t>(v & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    dst[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    dst[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

void writeLe16(uint8_t* dst, uint16_t v) noexcept
{
    dst[0] = static_cast<uint8_t>(v & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

juce::String postJsonRaw(const juce::String& urlStr,
                         const juce::String& extraHeaders,
                         const void* payload,
                         size_t payloadSize,
                         int& outStatus,
                         const std::atomic<bool>& cancel)
{
    outStatus = 0;
    if (cancel.load(std::memory_order_relaxed))
        return {};

    juce::URL url(urlStr);
    url = url.withPOSTData(juce::MemoryBlock(payload, payloadSize));

    juce::StringPairArray respHeaders;
    auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inPostData)
                    .withExtraHeaders(extraHeaders)
                    .withConnectionTimeoutMs(18000)
                    .withResponseHeaders(&respHeaders)
                    .withStatusCode(&outStatus)
                    .withNumRedirectsToFollow(3);

    auto stream = url.createInputStream(opts);
    if (stream == nullptr || cancel.load(std::memory_order_relaxed))
        return {};

    return stream->readEntireStreamAsString();
}
} // namespace

SpeechRecognizer::~SpeechRecognizer()
{
    cancel();
}

void SpeechRecognizer::cancel()
{
    cancelFlag.store(true, std::memory_order_relaxed);
    listening.store(false, std::memory_order_relaxed);

    if (activeProcessor != nullptr)
        activeProcessor->getVocalChain().stopTalkCapture();

    closeSystemMic();

    std::lock_guard<std::mutex> lock(workerMutex);
    if (workerThread.joinable())
        workerThread.join();

    transcribing.store(false, std::memory_order_relaxed);
}

void SpeechRecognizer::closeSystemMic()
{
    if (deviceManager != nullptr)
    {
        deviceManager->removeAudioCallback(this);
        deviceManager->closeAudioDevice();
        deviceManager.reset();
    }
}

void SpeechRecognizer::startListening(VoxCraftAudioProcessor& proc,
                                      const voxcraft::settings::PluginSettingsData& settings)
{
    cancel();
    cancelFlag.store(false, std::memory_order_relaxed);
    activeProcessor = &proc;

    {
        std::lock_guard<std::mutex> lock(micMutex);
        micRing16k.clear();
        micRing16k.reserve(static_cast<size_t>(kMaxRecordSamples));
        micPeak = 0.0f;
    }
    liveMicPeak.store(0.0f, std::memory_order_relaxed);
    micLpState = 0.0f;
    micPrevSample = 0.0f;
    micResamplePhase = 0.0;

    if (settings.talkInputSource != 2) // 0=Auto or 1=DAW Input Only
        proc.getVocalChain().startTalkCapture(settings.muteOutputDuringTalk);

    if (settings.talkInputSource != 1) // 0=Auto or 2=System Mic Only
    {
        deviceManager = std::make_unique<juce::AudioDeviceManager>();
        const auto err = deviceManager->initialise(1, 0, nullptr, true);
        if (err.isEmpty())
            deviceManager->addAudioCallback(this);
        else
            deviceManager.reset();
    }

    listening.store(true, std::memory_order_release);
}

void SpeechRecognizer::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    micDeviceSampleRate = (device != nullptr) ? std::max(8000.0, device->getCurrentSampleRate()) : 48000.0;
    micLpState = 0.0f;
    micPrevSample = 0.0f;
    micResamplePhase = 0.0;
}

void SpeechRecognizer::audioDeviceStopped() {}

void SpeechRecognizer::audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                                        int numInputChannels,
                                                        float* const* outputChannelData,
                                                        int numOutputChannels,
                                                        int numSamples,
                                                        const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
    }

    if (! listening.load(std::memory_order_relaxed) || numInputChannels <= 0 || inputChannelData[0] == nullptr)
        return;

    const float* in = inputChannelData[0];
    const double step = static_cast<double>(kTargetSampleRate) / std::max(8000.0, micDeviceSampleRate);
    const float lpAlpha = 1.0f - std::exp(-2.0f * 3.1415926535f * 6800.0f / static_cast<float>(micDeviceSampleRate));

    float blockMax = 0.0f;
    std::lock_guard<std::mutex> lock(micMutex);
    for (int i = 0; i < numSamples; ++i)
    {
        const float raw = std::clamp(in[i], -1.0f, 1.0f);
        blockMax = std::max(blockMax, std::abs(raw));
        micLpState += lpAlpha * (raw - micLpState);
        micResamplePhase += step;
        if (micResamplePhase >= 1.0)
        {
            micResamplePhase -= 1.0;
            if (static_cast<int>(micRing16k.size()) < kMaxRecordSamples)
            {
                const float interp = micPrevSample + (micLpState - micPrevSample) * static_cast<float>(1.0 - micResamplePhase);
                micRing16k.push_back(std::clamp(interp, -1.0f, 1.0f));
            }
        }
        micPrevSample = micLpState;
    }
    micPeak = std::max(micPeak, blockMax);
    liveMicPeak.store(std::max(blockMax, liveMicPeak.load(std::memory_order_relaxed) * 0.8f), std::memory_order_relaxed);
}

juce::MemoryBlock SpeechRecognizer::encodeWav16k(const std::vector<float>& mono16k)
{
    const uint32_t numSamples = static_cast<uint32_t>(mono16k.size());
    const uint32_t dataBytes  = numSamples * 2u;
    const uint32_t totalBytes = 44u + dataBytes;

    juce::MemoryBlock mb(totalBytes, true);
    auto* dst = static_cast<uint8_t*>(mb.getData());

    std::memcpy(dst + 0,  "RIFF", 4);
    writeLe32(dst + 4,    36u + dataBytes);
    std::memcpy(dst + 8,  "WAVE", 4);
    std::memcpy(dst + 12, "fmt ", 4);
    writeLe32(dst + 16,   16u);
    writeLe16(dst + 20,   1u);  // PCM
    writeLe16(dst + 22,   1u);  // Mono
    writeLe32(dst + 24,   static_cast<uint32_t>(kTargetSampleRate));
    writeLe32(dst + 28,   static_cast<uint32_t>(kTargetSampleRate * 2));
    writeLe16(dst + 32,   2u);
    writeLe16(dst + 34,   16u);
    std::memcpy(dst + 36, "data", 4);
    writeLe32(dst + 40,   dataBytes);

    for (uint32_t i = 0; i < numSamples; ++i)
    {
        const float clamped = std::clamp(mono16k[i], -1.0f, 1.0f);
        const int16_t pcm = static_cast<int16_t>(std::lrint(clamped * 32767.0f));
        writeLe16(dst + 44u + i * 2u, static_cast<uint16_t>(pcm));
    }

    return mb;
}

void SpeechRecognizer::stopAndTranscribeAsync(const AIConfig& aiCfg,
                                              const voxcraft::settings::PluginSettingsData& settings,
                                              std::function<void(SpeechResult)> onComplete)
{
    listening.store(false, std::memory_order_release);

    std::vector<float> dawSamples;
    float dawPeak = 0.0f;
    if (activeProcessor != nullptr)
    {
        activeProcessor->getVocalChain().stopTalkCapture();
        activeProcessor->getVocalChain().extractCapturedTalkAudio16k(dawSamples, dawPeak);
    }

    closeSystemMic();

    std::vector<float> micSamples;
    float localMicPeak = 0.0f;
    {
        std::lock_guard<std::mutex> lock(micMutex);
        micSamples = std::move(micRing16k);
        localMicPeak = micPeak;
    }

    std::vector<float> chosen;
    float chosenPeak = 0.0f;
    if (settings.talkInputSource == 1) // DAW only
    {
        chosen = std::move(dawSamples);
        chosenPeak = dawPeak;
    }
    else if (settings.talkInputSource == 2) // Mic only
    {
        chosen = std::move(micSamples);
        chosenPeak = localMicPeak;
    }
    else // Auto: prefer DAW track input if clear voice present, else OS mic
    {
        if (dawPeak > 0.008f && dawSamples.size() >= 3200)
        {
            chosen = std::move(dawSamples);
            chosenPeak = dawPeak;
        }
        else if (localMicPeak >= dawPeak && micSamples.size() >= 3200)
        {
            chosen = std::move(micSamples);
            chosenPeak = localMicPeak;
        }
        else
        {
            chosen = std::move(dawSamples);
            chosenPeak = dawPeak;
        }
    }

    if (chosen.size() < 3200 || chosenPeak < 0.003f)
    {
        SpeechResult res;
        res.success = false;
        res.errorMessage = voxcraft::i18n::trLang(voxcraft::i18n::StrId::talkEmptyErr, settings.speechLanguage);
        if (onComplete)
            juce::MessageManager::callAsync([cb = std::move(onComplete), r = std::move(res)]() mutable { cb(std::move(r)); });
        return;
    }

    juce::MemoryBlock wavData = encodeWav16k(chosen);
    transcribing.store(true, std::memory_order_release);

    std::lock_guard<std::mutex> lock(workerMutex);
    if (workerThread.joinable())
        workerThread.join();

    workerThread = std::thread([this, aiCfg, settings, wav = std::move(wavData), cb = std::move(onComplete)]() mutable
    {
        SpeechResult finalRes;

        if (settings.speechEngineMode == 0 && ! cancelFlag.load(std::memory_order_relaxed))
        {
            const juce::String gemKey = aiCfg.resolveApiKey(AIProvider::Gemini);
            const juce::String oaiKey = aiCfg.resolveApiKey(AIProvider::OpenAI);

            if (gemKey.isNotEmpty() && (aiCfg.resolveEffectiveProvider() == AIProvider::Gemini || oaiKey.isEmpty()))
                finalRes = transcribeWithGemini(aiCfg, settings, wav, cancelFlag);
            else if (oaiKey.isNotEmpty())
                finalRes = transcribeWithOpenAI(aiCfg, settings, wav, cancelFlag);

            if (! finalRes.success && gemKey.isNotEmpty() && oaiKey.isNotEmpty())
                finalRes = transcribeWithGemini(aiCfg, settings, wav, cancelFlag);
        }

        if (! finalRes.success && ! cancelFlag.load(std::memory_order_relaxed))
        {
            const auto offRes = transcribeOfflineOS(settings, wav, cancelFlag);
            if (offRes.success || finalRes.errorMessage.isEmpty())
                finalRes = offRes;
        }

        transcribing.store(false, std::memory_order_release);

        if (! cancelFlag.load(std::memory_order_relaxed) && cb)
            juce::MessageManager::callAsync([fn = std::move(cb), r = std::move(finalRes)]() mutable { fn(std::move(r)); });
    });
}

SpeechResult SpeechRecognizer::transcribeWithGemini(const AIConfig& aiCfg,
                                                    const voxcraft::settings::PluginSettingsData& settings,
                                                    const juce::MemoryBlock& wavData,
                                                    const std::atomic<bool>& cancel)
{
    SpeechResult res;
    const juce::String apiKey = aiCfg.resolveApiKey(AIProvider::Gemini);
    if (apiKey.isEmpty())
    {
        res.errorMessage = "Gemini API Key missing.";
        return res;
    }

    const juce::String endpoint = "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash:generateContent";

    auto* textPart = new juce::DynamicObject();
    textPart->setProperty("text",
        juce::String("Transcribe this voice command accurately for an audio vocal mixing plugin. Language hint: ")
        + settings.getSpeechLangCode()
        + ". Preserve artist names like JVKE, Bryant Barnes, d4vd, Laufey, Chappell Roan, ROSALIA, XXXTENTACION, Chris Grey, Alex Warren, Faouzia, Travis Scott, Don Toliver, Juice WRLD, The Weeknd, Billie Eilish, Rauw Alejandro, Bruno Mars. Output ONLY the clean spoken text, nothing else.");

    auto* inlineData = new juce::DynamicObject();
    inlineData->setProperty("mimeType", "audio/wav");
    inlineData->setProperty("data", wavData.toBase64Encoding());

    auto* audioPart = new juce::DynamicObject();
    audioPart->setProperty("inlineData", juce::var(inlineData));

    juce::Array<juce::var> parts;
    parts.add(juce::var(textPart));
    parts.add(juce::var(audioPart));

    auto* contentObj = new juce::DynamicObject();
    contentObj->setProperty("role", "user");
    contentObj->setProperty("parts", parts);

    juce::Array<juce::var> contents;
    contents.add(juce::var(contentObj));

    auto* genCfg = new juce::DynamicObject();
    genCfg->setProperty("temperature", 0.05);

    auto* body = new juce::DynamicObject();
    body->setProperty("contents", contents);
    body->setProperty("generationConfig", juce::var(genCfg));

    const juce::String json = juce::JSON::toString(juce::var(body), false);
    const juce::String headers = "Content-Type: application/json\r\nx-goog-api-key: " + apiKey + "\r\n";

    int status = 0;
    const juce::String raw = postJsonRaw(endpoint, headers, json.toRawUTF8(), json.getNumBytesAsUTF8(), status, cancel);
    if (status < 200 || status >= 300 || raw.isEmpty())
    {
        res.errorMessage = "Gemini STT HTTP " + juce::String(status);
        return res;
    }

    juce::var parsed;
    if (juce::JSON::parse(raw, parsed).wasOk() && parsed.isObject())
    {
        auto cands = parsed.getProperty("candidates", {});
        if (cands.isArray() && cands.size() > 0)
        {
            auto rParts = cands[0].getProperty("content", {}).getProperty("parts", {});
            if (rParts.isArray() && rParts.size() > 0)
            {
                const juce::String txt = rParts[0].getProperty("text", "").toString().trim();
                if (txt.isNotEmpty())
                {
                    res.success = true;
                    res.transcript = txt;
                    res.engineLabel = "Gemini Audio STT";
                    return res;
                }
            }
        }
    }
    res.errorMessage = "Gemini STT returned empty transcript.";
    return res;
}

SpeechResult SpeechRecognizer::transcribeWithOpenAI(const AIConfig& aiCfg,
                                                    const voxcraft::settings::PluginSettingsData& settings,
                                                    const juce::MemoryBlock& wavData,
                                                    const std::atomic<bool>& cancel)
{
    SpeechResult res;
    const juce::String apiKey = aiCfg.resolveApiKey(AIProvider::OpenAI);
    if (apiKey.isEmpty())
    {
        res.errorMessage = "OpenAI API Key missing.";
        return res;
    }

    const juce::String boundary = "----VoxCraftBoundary7d8e9f";
    juce::MemoryOutputStream body;

    auto appendField = [&](const juce::String& name, const juce::String& val)
    {
        body << "--" << boundary << "\r\n"
             << "Content-Disposition: form-data; name=\"" << name << "\"\r\n\r\n"
             << val << "\r\n";
    };

    appendField("model", "whisper-1");
    appendField("language", voxcraft::i18n::getWhisperLangCode(settings.speechLanguage));
    appendField("prompt", "VoxCraft AI vocal mix preset: JVKE, Bryant Barnes, Golden Hour, XXXTENTACION 2017, Chris Grey, Alex Warren, Faouzia, d4vd, Laufey, Don Toliver, Travis Scott, background vocals, ouvido esquerdo, auto-tune.");

    body << "--" << boundary << "\r\n"
         << "Content-Disposition: form-data; name=\"file\"; filename=\"talk.wav\"\r\n"
         << "Content-Type: audio/wav\r\n\r\n";
    body.write(wavData.getData(), wavData.getSize());
    body << "\r\n--" << boundary << "--\r\n";

    const juce::String headers =
        "Content-Type: multipart/form-data; boundary=" + boundary + "\r\n"
        "Authorization: Bearer " + apiKey + "\r\n";

    int status = 0;
    const juce::String raw = postJsonRaw(
        "https://api.openai.com/v1/audio/transcriptions",
        headers,
        body.getData(),
        body.getDataSize(),
        status,
        cancel);

    if (status < 200 || status >= 300 || raw.isEmpty())
    {
        res.errorMessage = "OpenAI Whisper HTTP " + juce::String(status);
        return res;
    }

    juce::var parsed;
    if (juce::JSON::parse(raw, parsed).wasOk() && parsed.isObject())
    {
        const juce::String txt = parsed.getProperty("text", "").toString().trim();
        if (txt.isNotEmpty())
        {
            res.success = true;
            res.transcript = txt;
            res.engineLabel = "OpenAI Whisper";
            return res;
        }
    }
    res.errorMessage = "OpenAI Whisper returned empty transcript.";
    return res;
}

SpeechResult SpeechRecognizer::transcribeOfflineOS(const voxcraft::settings::PluginSettingsData& settings,
                                                   const juce::MemoryBlock& wavData,
                                                   const std::atomic<bool>& cancel)
{
    SpeechResult res;
    const bool isPt = (settings.speechLanguage <= 1);

    auto tmpWav = juce::File::getSpecialLocation(juce::File::tempDirectory)
                      .getChildFile("voxcraft_talk_" + juce::String(juce::Random::getSystemRandom().nextInt(999999)) + ".wav");
    if (! tmpWav.replaceWithData(wavData.getData(), wavData.getSize()))
    {
        res.errorMessage = isPt ? "Erro ao criar WAV temporario." : "Failed to write temp WAV.";
        return res;
    }

#if JUCE_WINDOWS
    const juce::String escapedPath = tmpWav.getFullPathName().replace("'", "''");
    const juce::String psScript =
        "Add-Type -AssemblyName System.Speech; "
        "$culture = '" + juce::String(settings.getSpeechLangCode()) + "'; "
        "$infos = [System.Speech.Recognition.SpeechRecognitionEngine]::InstalledRecognizers(); "
        "$sel = $infos | Where-Object { $_.Culture.Name -eq $culture } | Select-Object -First 1; "
        "if (-not $sel) { $sel = $infos | Where-Object { $_.Culture.TwoLetterISOLanguageName -eq $culture.Substring(0,2) } | Select-Object -First 1; } "
        "if (-not $sel) { $sel = $infos | Select-Object -First 1; } "
        "$rec = New-Object System.Speech.Recognition.SpeechRecognitionEngine($sel); "
        "$phrases = New-Object System.Speech.Recognition.Choices @("
        "'JVKE', 'Golden Hour', 'Bryant Barnes', 'd4vd', 'Laufey', 'Chappell Roan', 'ROSALIA', "
        "'XXXTENTACION', 'XXXTENTACION 2017', 'XXXTENTACION 2018', 'Chris Grey', 'Alex Warren', 'Faouzia', "
        "'Travis Scott', 'The Weeknd 2011', 'Drake 2011', 'Don Toliver', 'Juice WRLD', 'The Weeknd', 'Billie Eilish', "
        "'Kanye West', 'Pop Smoke', 'Gracie Abrams', 'Lady Gaga', 'background vocals', 'harmonias', 'melhora a minha voz', "
        "'so no ouvido esquerdo', 'so no ouvido direito', 'centrar voz', 'mais autotune', 'menos autotune', "
        "'mais reverb', 'menos reverb', 'mais brilho', 'voz mais limpa', 'menos sibilancia', 'efeito telefone'"
        "); "
        "$gb = New-Object System.Speech.Recognition.GrammarBuilder; $gb.Append($phrases); "
        "$rec.LoadGrammar((New-Object System.Speech.Recognition.Grammar($gb))); "
        "$rec.LoadGrammar((New-Object System.Speech.Recognition.DictationGrammar)); "
        "$rec.SetInputToWaveFile('" + escapedPath + "'); "
        "$r = $rec.Recognize([TimeSpan]::FromSeconds(8)); "
        "$rec.Dispose(); "
        "if ($r -ne $null) { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8; Write-Output $r.Text }";

    juce::ChildProcess proc;
    if (! cancel.load(std::memory_order_relaxed)
        && proc.start(juce::StringArray{ "powershell.exe", "-NoProfile", "-NonInteractive", "-WindowStyle", "Hidden", "-Command", psScript }))
    {
        proc.waitForProcessToFinish(10000);
        const juce::String out = proc.readAllProcessOutput().trim();
        tmpWav.deleteFile();
        if (out.isNotEmpty())
        {
            res.success = true;
            res.transcript = out;
            res.engineLabel = "Windows Speech Offline";
            return res;
        }
    }
    tmpWav.deleteFile();
    res.errorMessage = isPt
        ? voxcraft::u8("Ditado offline n\xc3\xa3o reconheceu. Configura uma Gemini API Key (gratuita) nas Defini\xc3\xa7\xc3\xb5" "es ou escreve o pedido.")
        : "Offline speech engine could not recognize speech. Set a free Gemini API key in Settings or type your prompt.";
    return res;
#else
    juce::ChildProcess proc;
    if (! cancel.load(std::memory_order_relaxed)
        && proc.start(juce::StringArray{ "whisper-cli", "-f", tmpWav.getFullPathName(), "--no-timestamps", "-nt" }))
    {
        proc.waitForProcessToFinish(12000);
        const juce::String out = proc.readAllProcessOutput().trim();
        tmpWav.deleteFile();
        if (out.isNotEmpty())
        {
            res.success = true;
            res.transcript = out;
            res.engineLabel = "Whisper CLI Offline";
            return res;
        }
    }
    tmpWav.deleteFile();
    res.errorMessage = isPt
        ? voxcraft::u8("Adiciona uma Gemini API Key (gratuita) nas Defini\xc3\xa7\xc3\xb5" "es para ditar por voz, ou escreve diretamente na caixa!")
        : "Add a free Gemini API key in Settings for voice dictation, or type your prompt directly!";
    return res;
#endif
}

} // namespace voxcraft::ai
