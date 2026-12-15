#pragma once

#include "Localization.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <utility>

namespace voxcraft::settings
{

struct AudioSettingsSnapshot
{
    bool  studio4xOversampling = true;
    bool  bypassLoudnessMatch  = false;
    float referenceA4Hz        = 440.0f;
    float truePeakCeilingDb    = -1.0f;
    float targetLufs           = -14.0f;
};

struct PluginSettingsData
{
    // 1. Visual & Theme
    int  themeIndex         = 0;     // 0..7 curated color themes
    int  animationQuality   = 0;     // 0=Full 60fps, 1=Reduced 20fps, 2=Static
    int  uiSizePreset       = 1;     // 0=Compact 1060x690, 1=Default 1220x780, 2=Large 1380x870
    bool showTooltips       = true;
    int  uiLanguage         = 0;     // 0=PT-PT, 1=PT-BR, 2=EN, 3=ES, 4=FR, 5=DE, 6=IT

    // 2. Audio & Engine
    int   defaultEngineMode    = 1;     // 1=Studio HQ (Default), 0=Live Ultra-Low-Latency
    bool  studio4xOversampling = true;  // 4x oversampling on Tape & Exciter in Studio HQ mode
    bool  muteOutputDuringTalk = true;  // Silence monitor while user presses TALK
    int   talkInputSource      = 0;     // 0=Auto (DAW->Mic), 1=DAW Input Only, 2=System Mic Only
    float voiceScanDurationSec = 8.0f;  // 0=Manual, or 5.0 / 8.0 / 12.0 s
    bool  autoApplyDetectedKey = false; // Voice DNA NEVER auto-overwrites Tune Key (use AUTO-KEY in Tune instead)

    // 3. Auto-Gain & Calibration
    float targetLufs            = -14.0f; // -16 / -14 / -12 / -10
    float truePeakCeilingDb     = -1.0f;  // -1.0 / -0.5 / -0.3
    bool  autoLevelPresetSwitch = true;   // Preserve vs reset Auto-Gain calibration on preset switch
    bool  bypassLoudnessMatch   = false;  // Compensate Bypass volume vs processed output
    float referenceA4Hz         = 440.0f; // 440 / 432 / 442 Hz

    // 4. Speech Dictation (TALK)
    int  speechEngineMode      = 0;    // 0=Auto (Cloud->OS Offline), 1=OS Offline Only
    int  speechLanguage        = 0;    // 0=pt-PT, 1=pt-BR, 2=en-US, 3=es-ES, 4=fr-FR, 5=de-DE, 6=it-IT
    bool autoSubmitVoicePrompt = true; // Automatically execute AI Mix after dictation

    void sanitize() noexcept
    {
        themeIndex         = std::clamp(themeIndex, 0, 7);
        animationQuality   = std::clamp(animationQuality, 0, 2);
        uiSizePreset       = std::clamp(uiSizePreset, 0, 2);
        uiLanguage         = std::clamp(uiLanguage, 0, voxcraft::i18n::kNumLanguages - 1);

        defaultEngineMode  = std::clamp(defaultEngineMode, 0, 1);
        talkInputSource    = std::clamp(talkInputSource, 0, 2);
        if (voiceScanDurationSec > 0.1f)
            voiceScanDurationSec = std::clamp(voiceScanDurationSec, 3.0f, 30.0f);
        else
            voiceScanDurationSec = 0.0f;

        targetLufs         = std::clamp(targetLufs, -24.0f, -6.0f);
        truePeakCeilingDb  = std::clamp(truePeakCeilingDb, -3.0f, -0.1f);
        referenceA4Hz      = std::clamp(referenceA4Hz, 415.0f, 465.0f);

        speechEngineMode   = std::clamp(speechEngineMode, 0, 1);
        speechLanguage     = std::clamp(speechLanguage, 0, voxcraft::i18n::kNumLanguages - 1);
    }

    float getDetuneOffsetFromA4() const noexcept
    {
        return 1200.0f * std::log2(std::max(380.0f, referenceA4Hz) / 440.0f);
    }

    const char* getSpeechLangCode() const noexcept
    {
        return voxcraft::i18n::getLanguageIsoCode(speechLanguage);
    }

    std::pair<int, int> getPreferredWindowSize() const noexcept
    {
        switch (uiSizePreset)
        {
            case 0:  return { 1060, 690 };
            case 2:  return { 1380, 870 };
            default: return { 1220, 780 };
        }
    }
};

class PluginSettings
{
public:
    PluginSettings()
    {
        syncAudioAtomics(data);
        load();
    }

    static juce::File getSettingsFile()
    {
        auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                       .getChildFile("VoxCraftAudio")
                       .getChildFile("VoxCraftAI");
        dir.createDirectory();
        return dir.getChildFile("plugin_settings.json");
    }

    PluginSettingsData get() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return data;
    }

    // Lock-free snapshot safe to invoke every audio block inside processBlock()
    AudioSettingsSnapshot getAudioSnapshot() const noexcept
    {
        AudioSettingsSnapshot s;
        s.studio4xOversampling = atomStudio4x.load(std::memory_order_relaxed);
        s.bypassLoudnessMatch  = atomBypassMatch.load(std::memory_order_relaxed);
        s.referenceA4Hz        = atomRefA4Hz.load(std::memory_order_relaxed);
        s.truePeakCeilingDb    = atomTpCeilDb.load(std::memory_order_relaxed);
        s.targetLufs           = atomTargetLufs.load(std::memory_order_relaxed);
        return s;
    }

    void set(const PluginSettingsData& newData)
    {
        PluginSettingsData clean = newData;
        clean.sanitize();
        {
            std::lock_guard<std::mutex> lock(mutex);
            data = clean;
        }
        syncAudioAtomics(clean);
    }

    bool load()
    {
        return loadFromFile(getSettingsFile());
    }

    bool save(const PluginSettingsData& newData)
    {
        set(newData);
        return saveToFile(getSettingsFile());
    }

    bool loadFromFile(const juce::File& f)
    {
        if (! f.existsAsFile())
            return false;

        juce::var parsed;
        if (juce::JSON::parse(f.loadFileAsString(), parsed).failed() || ! parsed.isObject())
            return false;

        if (auto* obj = parsed.getDynamicObject())
        {
            PluginSettingsData loaded;
            auto getInt = [&](const char* k, int def) {
                return obj->hasProperty(k) ? static_cast<int>(obj->getProperty(k)) : def;
            };
            auto getFloat = [&](const char* k, float def) {
                return obj->hasProperty(k) ? static_cast<float>(static_cast<double>(obj->getProperty(k))) : def;
            };
            auto getBool = [&](const char* k, bool def) {
                return obj->hasProperty(k) ? static_cast<bool>(obj->getProperty(k)) : def;
            };

            loaded.themeIndex            = getInt("themeIndex", 0);
            loaded.animationQuality      = getInt("animationQuality", 0);
            loaded.uiSizePreset          = getInt("uiSizePreset", 1);
            loaded.showTooltips          = getBool("showTooltips", true);
            loaded.uiLanguage            = getInt("uiLanguage", 0);

            loaded.defaultEngineMode     = getInt("defaultEngineMode", 1);
            loaded.studio4xOversampling  = getBool("studio4xOversampling", true);
            loaded.muteOutputDuringTalk  = getBool("muteOutputDuringTalk", true);
            loaded.talkInputSource       = getInt("talkInputSource", 0);
            loaded.voiceScanDurationSec  = getFloat("voiceScanDurationSec", 8.0f);
            loaded.autoApplyDetectedKey  = getBool("autoApplyDetectedKey", true);

            loaded.targetLufs            = getFloat("targetLufs", -14.0f);
            loaded.truePeakCeilingDb     = getFloat("truePeakCeilingDb", -1.0f);
            loaded.autoLevelPresetSwitch = getBool("autoLevelPresetSwitch", true);
            loaded.bypassLoudnessMatch   = getBool("bypassLoudnessMatch", false);
            loaded.referenceA4Hz         = getFloat("referenceA4Hz", 440.0f);

            loaded.speechEngineMode      = getInt("speechEngineMode", 0);
            loaded.speechLanguage        = getInt("speechLanguage", 0);
            loaded.autoSubmitVoicePrompt = getBool("autoSubmitVoicePrompt", true);

            loaded.sanitize();
            {
                std::lock_guard<std::mutex> lock(mutex);
                data = loaded;
            }
            syncAudioAtomics(loaded);
            return true;
        }
        return false;
    }

    bool saveToFile(const juce::File& f) const
    {
        PluginSettingsData snap;
        {
            std::lock_guard<std::mutex> lock(mutex);
            snap = data;
        }
        if (auto parent = f.getParentDirectory(); ! parent.exists())
            parent.createDirectory();

        auto* obj = new juce::DynamicObject();
        obj->setProperty("themeIndex", snap.themeIndex);
        obj->setProperty("animationQuality", snap.animationQuality);
        obj->setProperty("uiSizePreset", snap.uiSizePreset);
        obj->setProperty("showTooltips", snap.showTooltips);
        obj->setProperty("uiLanguage", snap.uiLanguage);

        obj->setProperty("defaultEngineMode", snap.defaultEngineMode);
        obj->setProperty("studio4xOversampling", snap.studio4xOversampling);
        obj->setProperty("muteOutputDuringTalk", snap.muteOutputDuringTalk);
        obj->setProperty("talkInputSource", snap.talkInputSource);
        obj->setProperty("voiceScanDurationSec", snap.voiceScanDurationSec);
        obj->setProperty("autoApplyDetectedKey", snap.autoApplyDetectedKey);

        obj->setProperty("targetLufs", snap.targetLufs);
        obj->setProperty("truePeakCeilingDb", snap.truePeakCeilingDb);
        obj->setProperty("autoLevelPresetSwitch", snap.autoLevelPresetSwitch);
        obj->setProperty("bypassLoudnessMatch", snap.bypassLoudnessMatch);
        obj->setProperty("referenceA4Hz", snap.referenceA4Hz);

        obj->setProperty("speechEngineMode", snap.speechEngineMode);
        obj->setProperty("speechLanguage", snap.speechLanguage);
        obj->setProperty("autoSubmitVoicePrompt", snap.autoSubmitVoicePrompt);

        return f.replaceWithText(juce::JSON::toString(juce::var(obj), true));
    }

private:
    void syncAudioAtomics(const PluginSettingsData& s) noexcept
    {
        atomStudio4x.store(s.studio4xOversampling, std::memory_order_relaxed);
        atomBypassMatch.store(s.bypassLoudnessMatch, std::memory_order_relaxed);
        atomRefA4Hz.store(s.referenceA4Hz, std::memory_order_relaxed);
        atomTpCeilDb.store(s.truePeakCeilingDb, std::memory_order_relaxed);
        atomTargetLufs.store(s.targetLufs, std::memory_order_relaxed);
    }

    mutable std::mutex mutex;
    PluginSettingsData data;

    std::atomic<bool>  atomStudio4x    { true };
    std::atomic<bool>  atomBypassMatch { false };
    std::atomic<float> atomRefA4Hz     { 440.0f };
    std::atomic<float> atomTpCeilDb    { -1.0f };
    std::atomic<float> atomTargetLufs  { -14.0f };
};

} // namespace voxcraft::settings
