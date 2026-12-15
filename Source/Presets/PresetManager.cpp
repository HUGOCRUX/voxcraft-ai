#include "PresetManager.h"

namespace voxcraft::presets
{
namespace pid = voxcraft::params::ids;

PresetManager::PresetManager()
{
    buildFactoryPresets();
    loadFavoritesFromFile(getFavoritesFile());
}

std::map<juce::String, float> PresetManager::captureState(const juce::AudioProcessorValueTreeState& apvts)
{
    std::map<juce::String, float> state;
    for (const auto& s : voxcraft::params::getAllSpecs())
    {
        if (auto* raw = apvts.getRawParameterValue(s.id))
            state[s.id] = raw->load();
        else
            state[s.id] = s.defaultVal;
    }
    return state;
}

void PresetManager::applyStateImmediate(juce::AudioProcessorValueTreeState& apvts,
                                        const std::map<juce::String, float>& state)
{
    for (const auto& kv : state)
    {
        const auto* spec = voxcraft::params::findSpec(kv.first);
        if (spec == nullptr)
            continue;

        if (auto* param = apvts.getParameter(kv.first))
        {
            const float clamped = voxcraft::params::clampSpecValue(*spec, kv.second);
            const float norm = param->convertTo0to1(clamped);
            param->beginChangeGesture();
            param->setValueNotifyingHost(norm);
            param->endChangeGesture();
        }
    }
}

juce::File PresetManager::getUserPresetsDirectory()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("VoxCraftAudio")
                   .getChildFile("VoxCraftAI")
                   .getChildFile("Presets");
    dir.createDirectory();
    return dir;
}

juce::File PresetManager::getFavoritesFile()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("VoxCraftAudio")
                   .getChildFile("VoxCraftAI");
    dir.createDirectory();
    return dir.getChildFile("favorites.json");
}

bool PresetManager::isFavorite(const juce::String& presetName) const
{
    return favoriteNames.count(presetName.trim()) > 0;
}

bool PresetManager::toggleFavorite(const juce::String& presetName)
{
    const auto clean = presetName.trim();
    if (clean.isEmpty())
        return false;

    bool nowFav = false;
    if (favoriteNames.count(clean) > 0)
        favoriteNames.erase(clean);
    else
    {
        favoriteNames.insert(clean);
        nowFav = true;
    }
    saveFavoritesToFile(getFavoritesFile());
    return nowFav;
}

std::set<juce::String> PresetManager::getFavoriteNames() const
{
    return favoriteNames;
}

bool PresetManager::loadFavoritesFromFile(const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    juce::var parsed;
    if (juce::JSON::parse(file.loadFileAsString(), parsed).failed())
        return false;

    favoriteNames.clear();
    if (auto* arr = parsed.getArray())
    {
        for (const auto& v : *arr)
        {
            const auto name = v.toString().trim();
            if (name.isNotEmpty())
                favoriteNames.insert(name);
        }
        return true;
    }
    return false;
}

bool PresetManager::saveFavoritesToFile(const juce::File& file) const
{
    if (auto parent = file.getParentDirectory(); ! parent.exists())
        parent.createDirectory();

    juce::Array<juce::var> arr;
    for (const auto& name : favoriteNames)
        arr.add(name);
    return file.replaceWithText(juce::JSON::toString(juce::var(arr), true));
}

bool PresetManager::saveUserPreset(const juce::String& name, const juce::AudioProcessorValueTreeState& apvts)
{
    const auto safeName = juce::File::createLegalFileName(name.trim());
    if (safeName.isEmpty())
        return false;

    auto* root = new juce::DynamicObject();
    root->setProperty("name", name.trim());
    root->setProperty("category", "My Presets");
    root->setProperty("version", 2);

    auto* vals = new juce::DynamicObject();
    for (const auto& kv : captureState(apvts))
        vals->setProperty(kv.first, kv.second);
    root->setProperty("parameters", juce::var(vals));

    auto file = getUserPresetsDirectory().getChildFile(safeName + ".vxpreset");
    return file.replaceWithText(juce::JSON::toString(juce::var(root), true));
}

bool PresetManager::deleteUserPreset(const juce::String& name)
{
    const auto safeName = juce::File::createLegalFileName(name.trim());
    auto file = getUserPresetsDirectory().getChildFile(safeName + ".vxpreset");
    return file.existsAsFile() && file.deleteFile();
}

std::vector<Preset> PresetManager::getUserPresets() const
{
    std::vector<Preset> list;
    auto dir = getUserPresetsDirectory();
    auto files = dir.findChildFiles(juce::File::findFiles, false, "*.vxpreset");
    files.sort();

    for (const auto& f : files)
    {
        juce::var parsed;
        if (juce::JSON::parse(f.loadFileAsString(), parsed).wasOk() && parsed.isObject())
        {
            Preset p;
            p.isFactory = false;
            p.category = "My Presets";
            p.name = parsed.getProperty("name", f.getFileNameWithoutExtension()).toString();

            for (const auto& s : voxcraft::params::getAllSpecs())
                p.values[s.id] = s.defaultVal;

            auto paramsVar = parsed.getProperty("parameters", {});
            if (auto* obj = paramsVar.getDynamicObject())
            {
                for (const auto& prop : obj->getProperties())
                {
                    if (const auto* spec = voxcraft::params::findSpec(prop.name.toString()))
                        p.values[spec->id] = voxcraft::params::clampSpecValue(*spec, static_cast<float>(prop.value));
                }
            }
            list.push_back(std::move(p));
        }
    }
    return list;
}

std::vector<Preset> PresetManager::getAllPresets() const
{
    auto all = getUserPresets();
    all.insert(all.end(), factoryPresets.begin(), factoryPresets.end());
    return all;
}

void PresetManager::pushUndo(const juce::String& description,
                             const std::map<juce::String, float>& beforeState,
                             const std::map<juce::String, float>& afterState)
{
    undoStack.push_back({ description, beforeState, afterState });
    if (undoStack.size() > kMaxUndoDepth)
        undoStack.erase(undoStack.begin());
    redoStack.clear();
}

juce::String PresetManager::getUndoDescription() const
{
    return undoStack.empty() ? juce::String() : undoStack.back().description;
}

juce::String PresetManager::getRedoDescription() const
{
    return redoStack.empty() ? juce::String() : redoStack.back().description;
}

bool PresetManager::undo(juce::AudioProcessorValueTreeState& apvts, juce::String& outDesc)
{
    if (undoStack.empty())
        return false;
    auto entry = std::move(undoStack.back());
    undoStack.pop_back();
    outDesc = entry.description;
    applyStateImmediate(apvts, entry.beforeState);
    redoStack.push_back(std::move(entry));
    return true;
}

bool PresetManager::redo(juce::AudioProcessorValueTreeState& apvts, juce::String& outDesc)
{
    if (redoStack.empty())
        return false;
    auto entry = std::move(redoStack.back());
    redoStack.pop_back();
    outDesc = entry.description;
    applyStateImmediate(apvts, entry.afterState);
    undoStack.push_back(std::move(entry));
    return true;
}

void PresetManager::clearUndoHistory()
{
    undoStack.clear();
    redoStack.clear();
}

Preset PresetManager::makePreset(const juce::String& name,
                                 const juce::String& category,
                                 std::initializer_list<std::pair<const char*, float>> overrides)
{
    Preset p;
    p.name = name;
    p.category = category;
    p.isFactory = true;
    for (const auto& s : voxcraft::params::getAllSpecs())
        p.values[s.id] = s.defaultVal;

    for (const auto& kv : overrides)
    {
        if (const auto* spec = voxcraft::params::findSpec(kv.first))
            p.values[kv.first] = voxcraft::params::clampSpecValue(*spec, kv.second);
    }
    return p;
}

void PresetManager::buildFactoryPresets()
{
    factoryPresets.clear();
    factoryPresets.reserve(270);

    auto add = [&](const char* name, const char* cat,
                   std::initializer_list<std::pair<const char*, float>> ov)
    {
        factoryPresets.push_back(makePreset(voxcraft::u8(name), voxcraft::u8(cat), ov));
    };

    // ==================== 1. STUDIO STRIPS (12) ====================
    add("Default Strip", "Studio Strips", {
        {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 28}, {pid::eqCharacter, 0},
        {pid::eqLowCut, 85}, {pid::eqHighGain, 1.4f}, {pid::eqAir, 18},
        {pid::compCharacter, 0}, {pid::compAmount, 42}, {pid::glueAmount, 24},
        {pid::reverbType, 1}, {pid::reverbMix, 15}, {pid::reverbTime, 1.5f}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Auto-Leveled Recording", "Studio Strips", {
        {pid::tuneRetuneSpeed, 35}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 32}, {pid::gateThreshold, -56}, {pid::gateAmount, 36},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 92}, {pid::eqHighGain, 1.5f}, {pid::eqAir, 18},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::glueAmount, 28},
        {pid::reverbType, 4}, {pid::reverbMix, 12}, {pid::reverbTime, 1.1f}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Clean Broadcast Lead", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 36}, {pid::gateThreshold, -54}, {pid::gateAmount, 42},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 96}, {pid::eqLowGain, -1.0f},
        {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.4f}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 20},
        {pid::compCharacter, 0}, {pid::compAmount, 54}, {pid::glueAmount, 34},
        {pid::reverbType, 12}, {pid::reverbMix, 7}, {pid::reverbTime, 0.7f}, {pid::inputGain, 1.5f}, {pid::outputGain, 1.2f}
    });
    add("Podcast & Voiceover Pro", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 38}, {pid::deesserFocus, 6400},
        {pid::gateThreshold, -50}, {pid::gateAmount, 60}, {pid::gateRelease, 160},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 82}, {pid::eqLowGain, 2.0f},
        {pid::eqMidFreq, 380}, {pid::eqMidGain, -1.5f}, {pid::eqHighGain, 1.6f}, {pid::eqAir, 14},
        {pid::compCharacter, 3}, {pid::compAmount, 58}, {pid::glueAmount, 38}, {pid::tapeAmount, 24},
        {pid::spaceOn, 0}, {pid::inputGain, 1.5f}, {pid::outputGain, 1.2f}
    });
    add("Warm Analog Tube Strip", "Studio Strips", {
        {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::eqCharacter, 5}, {pid::eqLowCut, 78},
        {pid::eqLowGain, 1.8f}, {pid::eqHighGain, 1.0f}, {pid::eqAir, 16},
        {pid::compCharacter, 3}, {pid::compAmount, 48}, {pid::glueAmount, 34}, {pid::tapeAmount, 34},
        {pid::reverbType, 8}, {pid::reverbMix, 16}, {pid::reverbTime, 1.6f}, {pid::reverbTone, -18},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 20}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Transparent Master Vocal", "Studio Strips", {
        {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 30},
        {pid::eqCharacter, 0}, {pid::eqLowCut, 84}, {pid::eqHighGain, 1.2f}, {pid::eqAir, 16},
        {pid::compCharacter, 2}, {pid::compAmount, 38}, {pid::glueAmount, 28},
        {pid::reverbType, 1}, {pid::reverbMix, 14}, {pid::reverbTime, 1.4f}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Modern Crisp Tracking", "Studio Strips", {
        {pid::tuneRetuneSpeed, 45}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 35},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.0f}, {pid::eqAir, 26},
        {pid::compCharacter, 0}, {pid::compAmount, 50}, {pid::glueAmount, 30},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Tight Dry Rap Tracking", "Studio Strips", {
        {pid::tuneRetuneSpeed, 28}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 36},
        {pid::gateThreshold, -52}, {pid::gateAmount, 45},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 102}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.8f},
        {pid::compCharacter, 5}, {pid::compAmount, 62}, {pid::glueAmount, 36},
        {pid::reverbType, 12}, {pid::reverbMix, 8}, {pid::reverbTime, 0.7f}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Sibilance & Mud Fixer", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 68}, {pid::deesserFocus, 6700},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 115}, {pid::eqLowGain, -2.6f},
        {pid::eqMidFreq, 380}, {pid::eqMidGain, -2.5f}, {pid::eqHighGain, -0.5f}, {pid::eqAir, 10},
        {pid::compCharacter, 2}, {pid::compAmount, 44}, {pid::reverbMix, 12}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Bright Airy Polish", "Studio Strips", {
        {pid::tuneRetuneSpeed, 26}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 42},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 95}, {pid::eqHighGain, 2.8f}, {pid::eqAir, 38},
        {pid::compCharacter, 1}, {pid::compAmount, 48}, {pid::exciterAmount, 24},
        {pid::reverbType, 5}, {pid::reverbMix, 17}, {pid::reverbTone, 12}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Thick Vocal Presence", "Studio Strips", {
        {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 76}, {pid::eqLowGain, 2.2f},
        {pid::eqMidFreq, 1800}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 1.6f},
        {pid::compCharacter, 3}, {pid::compAmount, 54}, {pid::tapeAmount, 30},
        {pid::reverbType, 0}, {pid::reverbMix, 15}, {pid::reverbTime, 1.4f}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Raw Clean Preamp", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::cleanupOn, 0}, {pid::toneOn, 1}, {pid::eqCharacter, 0},
        {pid::eqLowCut, 75}, {pid::eqHighGain, 0.5f}, {pid::eqAir, 10},
        {pid::dynamicsOn, 1}, {pid::compCharacter, 2}, {pid::compAmount, 22}, {pid::tapeAmount, 18},
        {pid::spaceOn, 0}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });

    // ==================== 2. ARTISTS - MALE (36) ====================
    add("XXXTENTACION - 2016 Raw Look At Me", "Artists - Male", {
        {pid::tuneOn, 0}, {pid::tuneRetuneSpeed, 8}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 22}, {pid::gateThreshold, -54},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 112}, {pid::eqLowGain, -1.5f},
        {pid::eqMidFreq, 2400}, {pid::eqMidGain, 3.4f}, {pid::eqHighGain, 1.2f}, {pid::eqAir, 8},
        {pid::compCharacter, 5}, {pid::compAmount, 76}, {pid::glueAmount, 36}, {pid::tapeAmount, 42}, {pid::exciterAmount, 24},
        {pid::reverbType, 4}, {pid::reverbMix, 10}, {pid::reverbTime, 0.8f}, {pid::reverbTone, -26},
        {pid::fxOn, 1}, {pid::fx1Type, 6}, {pid::fx1Amount, 46}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("XXXTENTACION - 2017 '17' Lo-Fi Sad", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 25}, {pid::gateThreshold, -64}, {pid::gateAmount, 20},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 78}, {pid::eqHighCut, 13400},
        {pid::eqLowGain, 2.2f}, {pid::eqMidFreq, 520}, {pid::eqMidGain, 0.8f}, {pid::eqHighGain, -1.0f}, {pid::eqAir, 10},
        {pid::compCharacter, 2}, {pid::compAmount, 42}, {pid::glueAmount, 28}, {pid::tapeAmount, 36}, {pid::exciterAmount, 8},
        {pid::reverbType, 11}, {pid::reverbMix, 21}, {pid::reverbTime, 1.85f}, {pid::reverbTone, -34},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 22}, {pid::fx2Type, 1}, {pid::fx2Amount, 14}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("XXXTENTACION - 2018 '?' Melodic Trap", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 64}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::gateThreshold, -56}, {pid::gateAmount, 36},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 92}, {pid::eqHighCut, 17800},
        {pid::eqLowGain, -0.8f}, {pid::eqMidFreq, 2850}, {pid::eqMidGain, 2.0f}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 26},
        {pid::compCharacter, 0}, {pid::compAmount, 56}, {pid::glueAmount, 30}, {pid::tapeAmount, 20}, {pid::exciterAmount, 20},
        {pid::reverbType, 2}, {pid::reverbMix, 20}, {pid::reverbTime, 2.1f}, {pid::reverbTone, -18},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 13}, {pid::delayFeedback, 26}, {pid::delayTone, -24},
        {pid::spaceDuck, 56}, {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Chris Grey - Dark Moody R&B", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 52}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 36},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 84}, {pid::eqHighCut, 15800},
        {pid::eqLowGain, 1.2f}, {pid::eqMidFreq, 420}, {pid::eqMidGain, -1.2f}, {pid::eqHighGain, 1.5f}, {pid::eqAir, 24},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::glueAmount, 34}, {pid::tapeAmount, 28},
        {pid::reverbType, 2}, {pid::reverbMix, 25}, {pid::reverbTime, 2.7f}, {pid::reverbTone, -30},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 7}, {pid::delayMix, 14}, {pid::delayFeedback, 30}, {pid::delayTone, -35},
        {pid::spaceDuck, 60}, {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 18}, {pid::fx2Type, 1}, {pid::fx2Amount, 20}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Alex Warren - Emotional Pop Anthem", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 28}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 32},
        {pid::eqCharacter, 0}, {pid::eqLowCut, 85}, {pid::eqLowGain, 0.9f},
        {pid::eqMidFreq, 1800}, {pid::eqMidGain, 1.4f}, {pid::eqHighGain, 2.1f}, {pid::eqAir, 28},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::glueAmount, 36}, {pid::tapeAmount, 18}, {pid::exciterAmount, 20},
        {pid::reverbType, 9}, {pid::reverbMix, 22}, {pid::reverbTime, 2.3f}, {pid::reverbTone, -5},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 11}, {pid::spaceDuck, 58},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 18}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Don Toliver - Psyche Melodic", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 82}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100}, {pid::deesserAmount, 38},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 96}, {pid::eqLowGain, -1.2f},
        {pid::eqMidFreq, 1900}, {pid::eqMidGain, 1.6f}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 30},
        {pid::compCharacter, 4}, {pid::compAmount, 62}, {pid::glueAmount, 36}, {pid::tapeAmount, 22},
        {pid::reverbType, 2}, {pid::reverbMix, 26}, {pid::reverbTime, 2.8f}, {pid::reverbTone, -20},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 15}, {pid::delayFeedback, 32}, {pid::spaceDuck, 65},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 18}, {pid::fx2Type, 1}, {pid::fx2Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Travis Scott - Utopia Dark", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 90}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100}, {pid::deesserAmount, 40},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 102}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 2.2f},
        {pid::eqHighGain, 2.4f}, {pid::eqAir, 28},
        {pid::compCharacter, 5}, {pid::compAmount, 68}, {pid::glueAmount, 40}, {pid::tapeAmount, 26}, {pid::exciterAmount, 24},
        {pid::reverbType, 2}, {pid::reverbMix, 27}, {pid::reverbTime, 3.1f}, {pid::reverbTone, -26},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 7}, {pid::delayMix, 16}, {pid::delayFeedback, 34}, {pid::spaceDuck, 68},
        {pid::fxOn, 1}, {pid::fx1Type, 3}, {pid::fx1Amount, 12}, {pid::fx2Type, 1}, {pid::fx2Amount, 25}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 58}
    });
    add("Drake - Midnight OVO", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100}, {pid::deesserAmount, 36},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 82}, {pid::eqHighCut, 13800},
        {pid::eqLowGain, 1.4f}, {pid::eqMidFreq, 1350}, {pid::eqMidGain, 1.1f}, {pid::eqHighGain, -0.5f}, {pid::eqAir, 12},
        {pid::compCharacter, 3}, {pid::compAmount, 54}, {pid::glueAmount, 34}, {pid::tapeAmount, 30},
        {pid::reverbType, 8}, {pid::reverbMix, 21}, {pid::reverbTime, 2.2f}, {pid::reverbTone, -38},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 13}, {pid::delayTone, -45}, {pid::spaceDuck, 62},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 18}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("The Weeknd - After Hours Gloss", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 46}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 38},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 95}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.4f},
        {pid::eqHighGain, 2.4f}, {pid::eqAir, 34},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::glueAmount, 34}, {pid::exciterAmount, 22},
        {pid::reverbType, 5}, {pid::reverbMix, 24}, {pid::reverbTime, 2.4f}, {pid::reverbTone, 8},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14}, {pid::spaceDuck, 58},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 16}, {pid::fx2Type, 1}, {pid::fx2Amount, 20}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Post Malone - Melodic Wide", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 58}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 92}, {pid::eqMidFreq, 1850}, {pid::eqMidGain, 1.5f},
        {pid::eqHighGain, 2.0f}, {pid::eqAir, 26},
        {pid::compCharacter, 3}, {pid::compAmount, 54}, {pid::glueAmount, 32}, {pid::tapeAmount, 24},
        {pid::reverbType, 5}, {pid::reverbMix, 23}, {pid::reverbTime, 2.2f}, {pid::reverbTone, -8},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 13},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 20}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Frank Ocean - Blonde Analog", "Artists - Male", {
        {pid::tuneRetuneSpeed, 16}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 28},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 76}, {pid::eqHighCut, 15200},
        {pid::eqLowGain, 1.6f}, {pid::eqHighGain, 0.8f}, {pid::eqAir, 14},
        {pid::compCharacter, 2}, {pid::compAmount, 40}, {pid::glueAmount, 28}, {pid::tapeAmount, 32},
        {pid::reverbType, 4}, {pid::reverbMix, 14}, {pid::reverbTime, 1.1f}, {pid::reverbTone, -24},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 20}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Bryson Tiller - TrapSoul Dark", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 66}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 84}, {pid::eqHighCut, 14600}, {pid::eqLowGain, 1.5f},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::glueAmount, 32}, {pid::tapeAmount, 28},
        {pid::reverbType, 2}, {pid::reverbMix, 23}, {pid::reverbTime, 2.4f}, {pid::reverbTone, -34},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 7}, {pid::delayMix, 14}, {pid::delayTone, -40}, {pid::spaceDuck, 62}, {pid::deesserAmount, 30}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Brent Faiyaz - Wasteland Smooth", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 26}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 78}, {pid::eqHighCut, 14800}, {pid::eqLowGain, 1.8f},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::glueAmount, 32}, {pid::tapeAmount, 34},
        {pid::reverbType, 8}, {pid::reverbMix, 19}, {pid::reverbTime, 1.7f}, {pid::reverbTone, -28},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 24}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Giveon - Deep Baritone Velvet", "Artists - Male", {
        {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 68}, {pid::eqLowGain, 2.2f},
        {pid::eqMidFreq, 2100}, {pid::eqMidGain, 1.2f}, {pid::eqHighGain, 1.4f}, {pid::eqAir, 20},
        {pid::compCharacter, 3}, {pid::compAmount, 46}, {pid::glueAmount, 34}, {pid::tapeAmount, 24},
        {pid::reverbType, 1}, {pid::reverbMix, 19}, {pid::reverbTime, 1.8f}, {pid::reverbTone, -16}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Playboi Carti - Rage / WLR", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 98}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 2}, {pid::tuneBendMix, 16},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 120}, {pid::eqLowGain, -2.2f},
        {pid::eqMidFreq, 3100}, {pid::eqMidGain, 2.8f}, {pid::eqHighGain, 2.8f}, {pid::eqAir, 32},
        {pid::compCharacter, 5}, {pid::compAmount, 70}, {pid::glueAmount, 36}, {pid::exciterAmount, 28},
        {pid::reverbType, 1}, {pid::reverbMix, 15}, {pid::reverbTime, 1.4f},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 26}, {pid::fx2Type, 1}, {pid::fx2Amount, 22}, {pid::deesserAmount, 42}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Yeat - Tonka Rage", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 96}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -1.5f}, {pid::tuneBendMix, 14},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 108}, {pid::eqMidFreq, 2600}, {pid::eqMidGain, 2.2f},
        {pid::eqHighGain, 2.5f}, {pid::eqAir, 26},
        {pid::compCharacter, 4}, {pid::compAmount, 68}, {pid::glueAmount, 38},
        {pid::reverbType, 2}, {pid::reverbMix, 18}, {pid::reverbTime, 1.9f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 24}, {pid::fx2Type, 1}, {pid::fx2Amount, 26}, {pid::deesserAmount, 42}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Juice WRLD - Emo Melodic", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 78}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 96}, {pid::eqMidFreq, 2700}, {pid::eqMidGain, 2.1f},
        {pid::eqHighGain, 2.4f}, {pid::eqAir, 30},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::glueAmount, 34},
        {pid::reverbType, 9}, {pid::reverbMix, 23}, {pid::reverbTime, 2.4f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 14}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Lil Peep - Chorus Goth", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 88}, {pid::eqHighCut, 15200},
        {pid::eqMidFreq, 1900}, {pid::eqMidGain, 1.8f}, {pid::eqAir, 14},
        {pid::compCharacter, 3}, {pid::compAmount, 56}, {pid::tapeAmount, 32},
        {pid::reverbType, 5}, {pid::reverbMix, 24}, {pid::reverbTime, 2.1f}, {pid::reverbTone, -22},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 34}, {pid::fx2Type, 9}, {pid::fx2Amount, 16}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Future - Pluto Dark Lock", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 88}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 108}, {pid::eqLowGain, -1.6f},
        {pid::eqMidFreq, 2400}, {pid::eqMidGain, 2.0f}, {pid::eqHighGain, 2.1f},
        {pid::compCharacter, 5}, {pid::compAmount, 66}, {pid::glueAmount, 38},
        {pid::reverbType, 2}, {pid::reverbMix, 20}, {pid::reverbTime, 2.1f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 13}, {pid::deesserAmount, 30}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Lil Baby - Atlanta Pocket", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 84}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 110}, {pid::eqMidFreq, 3000}, {pid::eqMidGain, 2.3f}, {pid::eqHighGain, 2.4f},
        {pid::compCharacter, 0}, {pid::compAmount, 66}, {pid::glueAmount, 36},
        {pid::reverbType, 1}, {pid::reverbMix, 14}, {pid::reverbTime, 1.2f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 10}, {pid::deesserAmount, 42}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}, {pid::delayDuck, 48}
    });
    add("21 Savage - Dry Cold Rap", "Artists - Male", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 7}, {pid::eqLowCut, 90}, {pid::eqLowGain, 0.6f},
        {pid::eqMidFreq, 2000}, {pid::eqMidGain, 1.6f}, {pid::eqAir, 12},
        {pid::compCharacter, 5}, {pid::compAmount, 68}, {pid::glueAmount, 40}, {pid::tapeAmount, 22},
        {pid::reverbType, 12}, {pid::reverbMix, 8}, {pid::reverbTime, 0.7f}, {pid::deesserAmount, 38}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Kendrick Lamar - Surgical", "Artists - Male", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 38}, {pid::gateThreshold, -56}, {pid::gateAmount, 40},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 98}, {pid::eqMidFreq, 2600}, {pid::eqMidGain, 2.0f},
        {pid::compCharacter, 0}, {pid::compAmount, 64}, {pid::glueAmount, 36}, {pid::tapeAmount, 20},
        {pid::reverbType, 4}, {pid::reverbMix, 9}, {pid::reverbTime, 0.85f}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Eminem - Razor Staccato", "Artists - Male", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 44}, {pid::deesserFocus, 7400},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 110}, {pid::eqMidFreq, 3400}, {pid::eqMidGain, 2.6f}, {pid::eqHighGain, 2.4f},
        {pid::compCharacter, 5}, {pid::compAmount, 72}, {pid::glueAmount, 42},
        {pid::reverbType, 4}, {pid::reverbMix, 10}, {pid::reverbTime, 0.8f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 11}, {pid::delayFeedback, 12}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Central Cee - UK Drill", "Artists - Male", {
        {pid::tuneRetuneSpeed, 24}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::gateThreshold, -55}, {pid::gateAmount, 42},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 106}, {pid::eqMidFreq, 360}, {pid::eqMidGain, -2.0f}, {pid::eqHighGain, 2.4f},
        {pid::compCharacter, 5}, {pid::compAmount, 68}, {pid::glueAmount, 36},
        {pid::reverbType, 12}, {pid::reverbMix, 9}, {pid::reverbTime, 0.75f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 9}, {pid::deesserAmount, 42}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Justin Bieber - Gloss Pop", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 52}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 38},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.5f}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 50}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 19}, {pid::reverbTime, 1.7f}, {pid::reverbTone, 10},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 20}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Bruno Mars - Retro Silk", "Artists - Male", {
        {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 86}, {pid::eqLowGain, 1.0f},
        {pid::eqMidFreq, 2200}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 26},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 36}, {pid::tapeAmount, 26},
        {pid::reverbType, 5}, {pid::reverbMix, 18}, {pid::reverbTime, 1.7f},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 18}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Benson Boone - Arena Belt", "Artists - Male", {
        {pid::tuneRetuneSpeed, 26}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 36},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 92}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.2f},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 40}, {pid::tapeAmount, 20},
        {pid::reverbType, 9}, {pid::reverbMix, 23}, {pid::reverbTime, 2.4f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 11},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 18}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Teddy Swims - Soul Grit", "Artists - Male", {
        {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 76}, {pid::eqLowGain, 1.6f}, {pid::eqMidFreq, 1700}, {pid::eqMidGain, 1.4f},
        {pid::compCharacter, 3}, {pid::compAmount, 54}, {pid::glueAmount, 38}, {pid::tapeAmount, 30},
        {pid::reverbType, 8}, {pid::reverbMix, 21}, {pid::reverbTime, 2.0f},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 16}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Chase Atlantic - Dark Echo", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 68}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::eqHighCut, 16200}, {pid::eqAir, 24},
        {pid::compCharacter, 4}, {pid::compAmount, 56}, {pid::tapeAmount, 24},
        {pid::reverbType, 2}, {pid::reverbMix, 28}, {pid::reverbTime, 3.0f}, {pid::reverbTone, -28},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 16}, {pid::delayFeedback, 34},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 24}, {pid::fx2Type, 3}, {pid::fx2Amount, 12}, {pid::deesserAmount, 30}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 58}
    });
    add("Joji - Lo-Fi Sanctuary", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 80}, {pid::eqHighCut, 14200}, {pid::eqLowGain, 1.6f}, {pid::eqAir, 14},
        {pid::compCharacter, 2}, {pid::compAmount, 44}, {pid::glueAmount, 30}, {pid::tapeAmount, 34},
        {pid::reverbType, 11}, {pid::reverbMix, 26}, {pid::reverbTime, 2.8f}, {pid::reverbTone, -30},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 20}, {pid::fx2Type, 1}, {pid::fx2Amount, 18}, {pid::deesserAmount, 30}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("Bad Bunny - Urbano Groove", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 72}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 84}, {pid::eqMidFreq, 2300}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.2f},
        {pid::compCharacter, 0}, {pid::compAmount, 62}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 17}, {pid::reverbTime, 1.6f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 13}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Burna Boy - Afrobeats Warm", "Artists - Male", {
        {pid::tuneRetuneSpeed, 65}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 82}, {pid::eqLowGain, 1.0f}, {pid::eqHighGain, 1.8f},
        {pid::compCharacter, 1}, {pid::compAmount, 54}, {pid::tapeAmount, 22},
        {pid::reverbType, 8}, {pid::reverbMix, 20}, {pid::reverbTime, 1.9f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 14}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Slow J - Afro-Fado Soul", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 24}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 82}, {pid::eqHighCut, 16200}, {pid::eqLowGain, 1.3f}, {pid::eqAir, 22},
        {pid::compCharacter, 3}, {pid::compAmount, 52}, {pid::glueAmount, 36}, {pid::tapeAmount, 28},
        {pid::reverbType, 8}, {pid::reverbMix, 19}, {pid::reverbTime, 1.9f}, {pid::reverbTone, -18},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 10}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Plut\xc3\xb3nio - Trap/R&B PT", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 76}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.2f},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::glueAmount, 34},
        {pid::reverbType, 2}, {pid::reverbMix, 20}, {pid::reverbTime, 2.1f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 13}, {pid::spaceDuck, 62}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Matu\xc3\xaa - Trap BR Espacial", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 86}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 98}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 32},
        {pid::compCharacter, 4}, {pid::compAmount, 64}, {pid::glueAmount, 36},
        {pid::reverbType, 2}, {pid::reverbMix, 23}, {pid::reverbTime, 2.4f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 14}, {pid::spaceDuck, 64},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::deesserAmount, 42}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Sleep Token - Vessel Deep", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 40}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -2}, {pid::tuneBendMix, 15},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 78}, {pid::eqLowGain, 1.5f},
        {pid::compCharacter, 1}, {pid::compAmount, 56}, {pid::glueAmount, 40},
        {pid::reverbType, 13}, {pid::reverbMix, 28}, {pid::reverbTime, 3.4f}, {pid::reverbTone, -24},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 24}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });

    // ==================== 3. ARTISTS - FEMALE (25) ====================
    add("Faouzia - Powerhouse Cinematic", "Artists - Female", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 42}, {pid::deesserFocus, 7200},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 105}, {pid::eqLowGain, -1.2f},
        {pid::eqMidFreq, 2600}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.5f}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::glueAmount, 40}, {pid::exciterAmount, 22},
        {pid::reverbType, 7}, {pid::reverbMix, 23}, {pid::reverbTime, 2.5f}, {pid::reverbTone, 12},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12}, {pid::spaceDuck, 62},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("SZA - SOS Ethereal Silk", "Artists - Female", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 38}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 42},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 90}, {pid::eqHighCut, 16800}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 28},
        {pid::compCharacter, 1}, {pid::compAmount, 50}, {pid::glueAmount, 34}, {pid::tapeAmount, 26},
        {pid::reverbType, 8}, {pid::reverbMix, 23}, {pid::reverbTime, 2.3f}, {pid::reverbTone, -14},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 14}, {pid::fx2Type, 1}, {pid::fx2Amount, 18}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Billie Eilish - Close Whisper", "Artists - Female", {
        {pid::tuneRetuneSpeed, 12}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 34}, {pid::gateThreshold, -66}, {pid::gateAmount, 18},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 72}, {pid::eqLowGain, 2.0f},
        {pid::eqMidFreq, 420}, {pid::eqMidGain, -1.2f}, {pid::eqHighGain, 1.4f}, {pid::eqAir, 28},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::glueAmount, 36}, {pid::tapeAmount, 24},
        {pid::reverbType, 12}, {pid::reverbMix, 11}, {pid::reverbTime, 0.9f}, {pid::reverbTone, -18},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 14}, {pid::inputGain, 1.6f}, {pid::outputGain, 0.8f}
    });
    add("Ariana Grande - Crystal Air", "Artists - Female", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 34}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 46}, {pid::deesserFocus, 7400},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 108}, {pid::eqLowGain, -1.5f}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 38},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::glueAmount, 36}, {pid::exciterAmount, 20},
        {pid::reverbType, 1}, {pid::reverbMix, 21}, {pid::reverbTime, 2.0f}, {pid::reverbTone, 14},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 11},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 24}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Dua Lipa - Future Disco", "Artists - Female", {
        {pid::tuneRetuneSpeed, 32}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 40},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 98}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.6f}, {pid::eqHighGain, 2.4f},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 36},
        {pid::reverbType, 3}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 10}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Taylor Swift - Story Pop", "Artists - Female", {
        {pid::tuneRetuneSpeed, 24}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 36},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.0f}, {pid::eqAir, 26},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::glueAmount, 36}, {pid::tapeAmount, 18},
        {pid::reverbType, 5}, {pid::reverbMix, 18}, {pid::reverbTime, 1.8f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 16}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Adele - Timeless Ballad", "Artists - Female", {
        {pid::tuneRetuneSpeed, 10}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 32},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 78}, {pid::eqLowGain, 1.4f}, {pid::eqHighGain, 1.5f}, {pid::eqAir, 22},
        {pid::compCharacter, 2}, {pid::compAmount, 44}, {pid::glueAmount, 38}, {pid::tapeAmount, 22},
        {pid::reverbType, 9}, {pid::reverbMix, 23}, {pid::reverbTime, 2.5f}, {pid::reverbTone, -6}, {pid::inputGain, 1.6f}, {pid::outputGain, 0.8f}
    });
    add("Lana Del Rey - Vintage Noir", "Artists - Female", {
        {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 82}, {pid::eqHighCut, 14600}, {pid::eqLowGain, 1.5f}, {pid::eqAir, 18},
        {pid::compCharacter, 3}, {pid::compAmount, 46}, {pid::tapeAmount, 34},
        {pid::reverbType, 11}, {pid::reverbMix, 27}, {pid::reverbTime, 2.9f}, {pid::reverbTone, -26},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 20}, {pid::fx2Type, 1}, {pid::fx2Amount, 18}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Rihanna - Island Pop Gloss", "Artists - Female", {
        {pid::tuneRetuneSpeed, 28}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 38},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 30},
        {pid::compCharacter, 0}, {pid::compAmount, 56}, {pid::glueAmount, 36},
        {pid::reverbType, 5}, {pid::reverbMix, 20}, {pid::reverbTime, 2.0f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Beyonc\xc3\xa9 - Arena Queen", "Artists - Female", {
        {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 36},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 90}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.4f},
        {pid::compCharacter, 0}, {pid::compAmount, 56}, {pid::glueAmount, 40}, {pid::exciterAmount, 22},
        {pid::reverbType, 13}, {pid::reverbMix, 22}, {pid::reverbTime, 2.4f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Olivia Rodrigo - Alt-Pop Rock", "Artists - Female", {
        {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 36},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 98}, {pid::eqMidFreq, 2500}, {pid::eqMidGain, 2.0f}, {pid::eqHighGain, 2.2f},
        {pid::compCharacter, 5}, {pid::compAmount, 62}, {pid::glueAmount, 36},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 18}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Sabrina Carpenter - Espresso Silk", "Artists - Female", {
        {pid::tuneRetuneSpeed, 38}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 42},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 104}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 34},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 18}, {pid::reverbTime, 1.7f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Tate McRae - Pop Breath Edge", "Artists - Female", {
        {pid::tuneRetuneSpeed, 48}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 44},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 102}, {pid::eqHighGain, 2.5f}, {pid::eqAir, 36},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::glueAmount, 36},
        {pid::reverbType, 2}, {pid::reverbMix, 20}, {pid::reverbTime, 2.1f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 12}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Gracie Abrams - Bedroom Indie", "Artists - Female", {
        {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 0}, {pid::eqLowCut, 86}, {pid::eqLowGain, 1.0f}, {pid::eqAir, 24},
        {pid::compCharacter, 2}, {pid::compAmount, 42}, {pid::tapeAmount, 24},
        {pid::reverbType, 4}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Isabel LaRosa - Hypnotic Dark", "Artists - Female", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 45}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 92}, {pid::eqHighCut, 16000}, {pid::eqAir, 26},
        {pid::compCharacter, 1}, {pid::compAmount, 50}, {pid::tapeAmount, 24},
        {pid::reverbType, 2}, {pid::reverbMix, 28}, {pid::reverbTime, 3.0f}, {pid::reverbTone, -26},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 24}, {pid::fx2Type, 1}, {pid::fx2Amount, 22}, {pid::deesserAmount, 30}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Doja Cat - Scarlet Crisp", "Artists - Female", {
        {pid::tuneRetuneSpeed, 52}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 42},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 114}, {pid::eqMidFreq, 3200}, {pid::eqMidGain, 2.2f}, {pid::eqHighGain, 2.3f},
        {pid::compCharacter, 5}, {pid::compAmount, 66}, {pid::glueAmount, 36},
        {pid::reverbType, 1}, {pid::reverbMix, 13}, {pid::reverbTime, 1.1f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 9}, {pid::delayMix, 10}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Rosal\xc3\xad" "a - Motomami Crisp", "Artists - Female", {
        {pid::tuneRetuneSpeed, 56}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100}, {pid::deesserAmount, 40},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 102}, {pid::eqMidFreq, 2500}, {pid::eqMidGain, 1.8f}, {pid::eqAir, 32},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 17}, {pid::reverbTime, 1.5f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 20}
    });
    add("Karol G - Tropicoqueta Urbano", "Artists - Female", {
        {pid::tuneRetuneSpeed, 64}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 28},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 18}, {pid::reverbTime, 1.6f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 12}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Amy Winehouse - Back To Black", "Artists - Female", {
        {pid::tuneRetuneSpeed, 12}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 82}, {pid::eqHighCut, 14800}, {pid::eqLowGain, 1.6f}, {pid::eqAir, 14},
        {pid::compCharacter, 3}, {pid::compAmount, 48}, {pid::glueAmount, 34}, {pid::tapeAmount, 36},
        {pid::reverbType, 11}, {pid::reverbMix, 22}, {pid::reverbTime, 2.0f}, {pid::reverbTone, -26},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 20}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Tems / Jorja Smith - Afro Soul", "Artists - Female", {
        {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 84}, {pid::eqLowGain, 1.2f}, {pid::eqAir, 22},
        {pid::compCharacter, 1}, {pid::compAmount, 48}, {pid::tapeAmount, 28},
        {pid::reverbType, 8}, {pid::reverbMix, 21}, {pid::reverbTime, 2.1f}, {pid::reverbTone, -18}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Charli XCX - Brat Club Hyper", "Artists - Female", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 90}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100}, {pid::deesserAmount, 42},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 118}, {pid::eqHighGain, 3.0f}, {pid::eqAir, 40},
        {pid::compCharacter, 4}, {pid::compAmount, 68}, {pid::exciterAmount, 28},
        {pid::reverbType, 3}, {pid::reverbMix, 16}, {pid::reverbTime, 1.3f},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("PinkPantheress - UK Garage Air", "Artists - Female", {
        {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 108}, {pid::eqHighGain, 2.0f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 48},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.4f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 9}, {pid::delayMix, 12}, {pid::deesserAmount, 42}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("B\xc3\xa1rbara Bandeira - Pop PT", "Artists - Female", {
        {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 38},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 50}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 18}, {pid::reverbTime, 1.7f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 18}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Anitta / Lu\xc3\xadsa Sonza - Pop BR", "Artists - Female", {
        {pid::tuneRetuneSpeed, 44}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 42},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 100}, {pid::eqMidFreq, 2600}, {pid::eqMidGain, 1.6f}, {pid::eqHighGain, 2.4f},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::glueAmount, 36},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 11},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 20}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Hayley Williams - Pop Punk Lead", "Artists - Female", {
        {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 38},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 104}, {pid::eqMidFreq, 2700}, {pid::eqMidGain, 2.2f},
        {pid::compCharacter, 5}, {pid::compAmount, 64}, {pid::glueAmount, 38},
        {pid::reverbType, 0}, {pid::reverbMix, 15}, {pid::reverbTime, 1.4f},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 16}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });

    // ==================== 4. BACKGROUND & HARMONIES (16) ====================
    add("BGV - Lush Velvet Bed", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 55}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100}, {pid::deesserAmount, 46},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 135}, {pid::eqHighCut, 14500},
        {pid::eqLowGain, -1.5f}, {pid::eqMidFreq, 1800}, {pid::eqMidGain, -3.2f}, {pid::eqHighGain, -0.8f}, {pid::eqAir, 14},
        {pid::compCharacter, 4}, {pid::compAmount, 62}, {pid::glueAmount, 44}, {pid::tapeAmount, 24},
        {pid::reverbType, 8}, {pid::reverbMix, 30}, {pid::reverbTime, 2.6f}, {pid::reverbTone, -22}, {pid::spaceDuck, 30},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 28}, {pid::fx2Type, 1}, {pid::fx2Amount, 42}, {pid::fx2PostSpace, 1}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("BGV - Airy Whisper Pad", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 52},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 160}, {pid::eqLowGain, -2.5f},
        {pid::eqMidFreq, 1500}, {pid::eqMidGain, -3.5f}, {pid::eqHighGain, 1.5f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 64}, {pid::glueAmount, 46},
        {pid::reverbType, 10}, {pid::reverbMix, 36}, {pid::reverbTime, 3.6f}, {pid::reverbTone, -12}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 32}, {pid::fx2Type, 1}, {pid::fx2Amount, 48}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("BGV - Warm Low Support", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 50}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 44},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 88}, {pid::eqHighCut, 12000},
        {pid::eqLowGain, 1.4f}, {pid::eqMidFreq, 1900}, {pid::eqMidGain, -3.0f}, {pid::eqHighGain, -1.8f},
        {pid::compCharacter, 3}, {pid::compAmount, 60}, {pid::tapeAmount, 32},
        {pid::reverbType, 2}, {pid::reverbMix, 25}, {pid::reverbTime, 2.2f}, {pid::reverbTone, -32},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 34}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("BGV - Gospel Choir Cloud", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 38}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 44},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 120}, {pid::eqMidFreq, 1700}, {pid::eqMidGain, -2.4f},
        {pid::compCharacter, 1}, {pid::compAmount, 58}, {pid::glueAmount, 48},
        {pid::reverbType, 13}, {pid::reverbMix, 34}, {pid::reverbTime, 3.2f}, {pid::reverbTone, -10},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 38}, {pid::fx2Type, 1}, {pid::fx2Amount, 45}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("BGV - Wide Pop Double", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100}, {pid::deesserAmount, 48},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 140}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, -2.6f}, {pid::eqHighGain, 1.4f},
        {pid::compCharacter, 4}, {pid::compAmount, 66},
        {pid::reverbType, 5}, {pid::reverbMix, 22}, {pid::reverbTime, 2.0f},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 32}, {pid::fx2Type, 1}, {pid::fx2Amount, 50}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("BGV - R&B Silk Backing", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 56}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100}, {pid::deesserAmount, 45},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 125}, {pid::eqHighCut, 14800},
        {pid::eqMidFreq, 1800}, {pid::eqMidGain, -2.8f}, {pid::eqAir, 20},
        {pid::compCharacter, 1}, {pid::compAmount, 58}, {pid::glueAmount, 42}, {pid::tapeAmount, 28},
        {pid::reverbType, 8}, {pid::reverbMix, 28}, {pid::reverbTime, 2.5f}, {pid::reverbTone, -24},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 24}, {pid::fx2Type, 1}, {pid::fx2Amount, 38}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("BGV - Dark Trap Atmosphere", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 90}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 150}, {pid::eqHighCut, 11500}, {pid::eqMidFreq, 1800}, {pid::eqMidGain, -3.0f},
        {pid::compCharacter, 4}, {pid::compAmount, 65},
        {pid::reverbType, 2}, {pid::reverbMix, 38}, {pid::reverbTime, 3.6f}, {pid::reverbTone, -36}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 20}, {pid::delayFeedback, 40},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 45}, {pid::deesserAmount, 30}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}, {pid::delayDuck, 66}
    });
    add("Harmony - High Shimmer (+1 Oct)", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 0}, {pid::tuneBendMix, 44},
        {pid::deesserAmount, 44}, {pid::eqCharacter, 4}, {pid::eqLowCut, 140},
        {pid::eqMidFreq, 1900}, {pid::eqMidGain, -2.4f}, {pid::eqAir, 24},
        {pid::compCharacter, 1}, {pid::compAmount, 58},
        {pid::reverbType, 6}, {pid::reverbMix, 26}, {pid::reverbTime, 2.3f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 36}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Harmony - Deep Shadow (-1 Oct)", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 60}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -1.5f}, {pid::tuneBendMix, 40},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 92}, {pid::eqMidFreq, 1800}, {pid::eqMidGain, -2.4f},
        {pid::compCharacter, 3}, {pid::compAmount, 56},
        {pid::reverbType, 8}, {pid::reverbMix, 24}, {pid::reverbTime, 2.1f}, {pid::reverbTone, -22},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 32}, {pid::deesserAmount, 34}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Harmony - Sweet Formant Lift", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 65}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 3.0f}, {pid::tuneBendMix, 30},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 130}, {pid::eqAir, 26},
        {pid::compCharacter, 1}, {pid::compAmount, 54},
        {pid::reverbType, 5}, {pid::reverbMix, 24}, {pid::reverbTime, 2.0f},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22}, {pid::deesserAmount, 34}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Harmony - Dark Formant Layer", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 72}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -3.5f}, {pid::tuneBendMix, 34},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 98}, {pid::eqHighCut, 14000},
        {pid::compCharacter, 4}, {pid::compAmount, 60},
        {pid::reverbType, 2}, {pid::reverbMix, 24}, {pid::reverbTime, 2.4f}, {pid::reverbTone, -30},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 28}, {pid::deesserAmount, 30}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Harmony - Tucked Pop Layer", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 58}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100}, {pid::deesserAmount, 46},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 145}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, -2.8f},
        {pid::compCharacter, 2}, {pid::compAmount, 56}, {pid::glueAmount, 40},
        {pid::reverbType, 5}, {pid::reverbMix, 24}, {pid::reverbTime, 2.0f},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 26}, {pid::fx2Type, 1}, {pid::fx2Amount, 36}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Ad-Lib - Trap Echo Cavern", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 86}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 180}, {pid::eqHighCut, 12000}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, 1.6f},
        {pid::compCharacter, 4}, {pid::compAmount, 62},
        {pid::reverbType, 2}, {pid::reverbMix, 32}, {pid::reverbTime, 3.2f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 24}, {pid::delayFeedback, 46}, {pid::spaceDuck, 30},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 38}, {pid::deesserAmount, 38}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}, {pid::delayDuck, 66}
    });
    add("Ad-Lib - Vintage Phone", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 75}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 200}, {pid::eqHighCut, 9000},
        {pid::compCharacter, 5}, {pid::compAmount, 64},
        {pid::reverbType, 4}, {pid::reverbMix, 16}, {pid::reverbTime, 1.3f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 7}, {pid::delayMix, 18}, {pid::delayFeedback, 34},
        {pid::fxOn, 1}, {pid::fx1Type, 10}, {pid::fx1Amount, 85}, {pid::deesserAmount, 34}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}, {pid::delayDuck, 58}
    });
    add("Ad-Lib - Punchy Slapback", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 45}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 165}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 2.0f},
        {pid::compCharacter, 5}, {pid::compAmount, 66},
        {pid::reverbType, 1}, {pid::reverbMix, 14}, {pid::reverbTime, 1.2f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 22}, {pid::delayFeedback, 16}, {pid::deesserAmount, 34}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}, {pid::delayDuck, 58}
    });
    add("Gang Vocal - Wide Energy", "Background & Harmonies", {
        {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 130}, {pid::eqMidFreq, 2200}, {pid::eqMidGain, 1.5f},
        {pid::compCharacter, 4}, {pid::compAmount, 68}, {pid::glueAmount, 44},
        {pid::reverbType, 13}, {pid::reverbMix, 22}, {pid::reverbTime, 1.9f},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 36}, {pid::fx2Type, 1}, {pid::fx2Amount, 52}, {pid::deesserAmount, 34}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });

    // ==================== 5. SPATIAL & SINGLE-EAR (12) ====================
    add("Left Ear Only - Clean Lead (100% L)", "Spatial & Single-Ear", {
        {pid::globalPan, -100.0f}, {pid::tuneRetuneSpeed, 36}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 95}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 24},
        {pid::compCharacter, 0}, {pid::compAmount, 52}, {pid::glueAmount, 32},
        {pid::reverbType, 1}, {pid::reverbMix, 15}, {pid::reverbTime, 1.4f}, {pid::deesserAmount, 34}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}
    });
    add("Right Ear Only - Clean Lead (100% R)", "Spatial & Single-Ear", {
        {pid::globalPan, 100.0f}, {pid::tuneRetuneSpeed, 36}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 95}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 24},
        {pid::compCharacter, 0}, {pid::compAmount, 52}, {pid::glueAmount, 32},
        {pid::reverbType, 1}, {pid::reverbMix, 15}, {pid::reverbTime, 1.4f}, {pid::deesserAmount, 34}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}
    });
    add("Left Ear Only - Intimate Whisper", "Spatial & Single-Ear", {
        {pid::globalPan, -100.0f}, {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 76}, {pid::eqLowGain, 1.8f}, {pid::eqAir, 32},
        {pid::compCharacter, 2}, {pid::compAmount, 54}, {pid::tapeAmount, 26},
        {pid::reverbType, 12}, {pid::reverbMix, 12}, {pid::reverbTime, 1.0f}, {pid::deesserAmount, 42}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}
    });
    add("Right Ear Only - Intimate Whisper", "Spatial & Single-Ear", {
        {pid::globalPan, 100.0f}, {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 76}, {pid::eqLowGain, 1.8f}, {pid::eqAir, 32},
        {pid::compCharacter, 2}, {pid::compAmount, 54}, {pid::tapeAmount, 26},
        {pid::reverbType, 12}, {pid::reverbMix, 12}, {pid::reverbTime, 1.0f}, {pid::deesserAmount, 42}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}
    });
    add("Left Pocket - Ad-Lib (75% L)", "Spatial & Single-Ear", {
        {pid::globalPan, -75.0f}, {pid::tuneRetuneSpeed, 78}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 165}, {pid::eqHighCut, 13000},
        {pid::compCharacter, 4}, {pid::compAmount, 62},
        {pid::reverbType, 2}, {pid::reverbMix, 22}, {pid::reverbTime, 2.1f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 16}, {pid::deesserAmount, 34}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}, {pid::delayDuck, 58}
    });
    add("Right Pocket - Ad-Lib (75% R)", "Spatial & Single-Ear", {
        {pid::globalPan, 75.0f}, {pid::tuneRetuneSpeed, 78}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 165}, {pid::eqHighCut, 13000},
        {pid::compCharacter, 4}, {pid::compAmount, 62},
        {pid::reverbType, 2}, {pid::reverbMix, 22}, {pid::reverbTime, 2.1f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 16}, {pid::deesserAmount, 34}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}, {pid::delayDuck, 58}
    });
    add("Left Ear Only - Phone Call (100% L)", "Spatial & Single-Ear", {
        {pid::globalPan, -100.0f}, {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 190}, {pid::eqHighCut, 9500},
        {pid::compCharacter, 5}, {pid::compAmount, 64},
        {pid::reverbType, 4}, {pid::reverbMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 10}, {pid::fx1Amount, 88}, {pid::deesserAmount, 34}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}
    });
    add("Right Ear Only - Phone Call (100% R)", "Spatial & Single-Ear", {
        {pid::globalPan, 100.0f}, {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 190}, {pid::eqHighCut, 9500},
        {pid::compCharacter, 5}, {pid::compAmount, 64},
        {pid::reverbType, 4}, {pid::reverbMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 10}, {pid::fx1Amount, 88}, {pid::deesserAmount, 34}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}
    });
    add("Left Stack - Tucked Harmony (80% L)", "Spatial & Single-Ear", {
        {pid::globalPan, -80.0f}, {pid::tuneRetuneSpeed, 58}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 145}, {pid::eqMidFreq, 1850}, {pid::eqMidGain, -2.6f},
        {pid::compCharacter, 1}, {pid::compAmount, 58}, {pid::glueAmount, 40},
        {pid::reverbType, 5}, {pid::reverbMix, 22}, {pid::reverbTime, 2.0f}, {pid::deesserAmount, 34}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Right Stack - Tucked Harmony (80% R)", "Spatial & Single-Ear", {
        {pid::globalPan, 80.0f}, {pid::tuneRetuneSpeed, 58}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 145}, {pid::eqMidFreq, 1850}, {pid::eqMidGain, -2.6f},
        {pid::compCharacter, 1}, {pid::compAmount, 58}, {pid::glueAmount, 40},
        {pid::reverbType, 5}, {pid::reverbMix, 22}, {pid::reverbTime, 2.0f}, {pid::deesserAmount, 34}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Wide Stereo Halo - Centered Core", "Spatial & Single-Ear", {
        {pid::globalPan, 0.0f}, {pid::tuneRetuneSpeed, 40}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 92}, {pid::eqAir, 30},
        {pid::compCharacter, 0}, {pid::compAmount, 52},
        {pid::reverbType, 9}, {pid::reverbMix, 24}, {pid::reverbTime, 2.5f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 48}, {pid::fx1PostSpace, 1}, {pid::deesserAmount, 42}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}
    });
    add("Ear Candy - Ping-Pong Bounce", "Spatial & Single-Ear", {
        {pid::globalPan, 0.0f}, {pid::tuneRetuneSpeed, 72}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 100}, {pid::eqAir, 28},
        {pid::compCharacter, 0}, {pid::compAmount, 54},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.6f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 7}, {pid::delayMix, 22}, {pid::delayFeedback, 44}, {pid::spaceDuck, 62}, {pid::deesserAmount, 42}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}, {pid::delayDuck, 66}
    });

    // ==================== 6. HIP-HOP & TRAP (14) ====================
    add("Melodic Trap Lead", "Hip-Hop & Trap", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 80}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 98}, {pid::eqMidFreq, 2500}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.2f},
        {pid::compCharacter, 0}, {pid::compAmount, 62}, {pid::glueAmount, 36},
        {pid::reverbType, 2}, {pid::reverbMix, 20}, {pid::reverbTime, 2.2f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 13}, {pid::spaceDuck, 58}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Hard Auto-Tune Trap", "Hip-Hop & Trap", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 96}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 108}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 26},
        {pid::compCharacter, 4}, {pid::compAmount, 66}, {pid::glueAmount, 38},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f}, {pid::deesserAmount, 42}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Dark Drill Lead", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::gateThreshold, -54}, {pid::gateAmount, 44},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 108}, {pid::eqMidFreq, 380}, {pid::eqMidGain, -2.0f}, {pid::eqHighGain, 2.3f},
        {pid::compCharacter, 5}, {pid::compAmount, 68}, {pid::glueAmount, 38},
        {pid::reverbType, 12}, {pid::reverbMix, 9}, {pid::reverbTime, 0.8f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 10}, {pid::deesserAmount, 30}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Boom Bap Classic NY", "Hip-Hop & Trap", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 3}, {pid::eqLowCut, 86}, {pid::eqLowGain, 1.0f},
        {pid::eqMidFreq, 2000}, {pid::eqMidGain, 1.6f}, {pid::eqHighGain, 1.4f},
        {pid::compCharacter, 5}, {pid::compAmount, 64}, {pid::tapeAmount, 32},
        {pid::reverbType, 4}, {pid::reverbMix, 10}, {pid::reverbTime, 0.9f}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Rage Distortion Lead", "Hip-Hop & Trap", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 95}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 26}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 118}, {pid::eqMidFreq, 2800}, {pid::eqMidGain, 2.6f},
        {pid::compCharacter, 5}, {pid::compAmount, 72},
        {pid::reverbType, 2}, {pid::reverbMix, 16}, {pid::reverbTime, 1.6f},
        {pid::fxOn, 1}, {pid::fx1Type, 6}, {pid::fx1Amount, 32}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Emo Rap Guitar Blend", "Hip-Hop & Trap", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 68}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.0f}, {pid::eqAir, 24},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 34},
        {pid::reverbType, 9}, {pid::reverbMix, 22}, {pid::reverbTime, 2.3f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 14}, {pid::deesserAmount, 38}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("TrapSoul Satin", "Hip-Hop & Trap", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 60}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 84}, {pid::eqHighCut, 14800}, {pid::eqLowGain, 1.4f},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::tapeAmount, 28},
        {pid::reverbType, 2}, {pid::reverbMix, 23}, {pid::reverbTime, 2.4f}, {pid::reverbTone, -32},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 7}, {pid::delayMix, 14}, {pid::deesserAmount, 38}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("West Coast Bounce", "Hip-Hop & Trap", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 7}, {pid::eqLowCut, 96}, {pid::eqMidFreq, 2200}, {pid::eqMidGain, 2.0f},
        {pid::compCharacter, 5}, {pid::compAmount, 66}, {pid::tapeAmount, 24},
        {pid::reverbType, 4}, {pid::reverbMix, 11}, {pid::reverbTime, 0.95f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 9}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Space Cloud Rap", "Hip-Hop & Trap", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 86}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 92}, {pid::eqAir, 26},
        {pid::compCharacter, 4}, {pid::compAmount, 56},
        {pid::reverbType, 10}, {pid::reverbMix, 30}, {pid::reverbTime, 3.2f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 7}, {pid::delayMix, 17},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22}, {pid::deesserAmount, 38}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 58}
    });
    add("Fast Flow Chopper", "Hip-Hop & Trap", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 46}, {pid::eqCharacter, 2}, {pid::eqLowCut, 115},
        {pid::eqMidFreq, 3300}, {pid::eqMidGain, 2.4f}, {pid::eqHighGain, 2.2f},
        {pid::compCharacter, 5}, {pid::compAmount, 72}, {pid::glueAmount, 40},
        {pid::reverbType, 12}, {pid::reverbMix, 7}, {pid::reverbTime, 0.6f}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Pluggnb Gloss", "Hip-Hop & Trap", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 84}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 98}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 54},
        {pid::reverbType, 6}, {pid::reverbMix, 22}, {pid::reverbTime, 2.1f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 24}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Latin Trap Fuego", "Hip-Hop & Trap", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 78}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.8f},
        {pid::compCharacter, 0}, {pid::compAmount, 62},
        {pid::reverbType, 1}, {pid::reverbMix, 17}, {pid::reverbTime, 1.6f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 13}, {pid::deesserAmount, 38}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Gritty Memphis Tape", "Hip-Hop & Trap", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 5}, {pid::eqLowCut, 120}, {pid::eqHighCut, 11500},
        {pid::eqMidFreq, 1800}, {pid::eqMidGain, 2.2f},
        {pid::compCharacter, 4}, {pid::compAmount, 68}, {pid::tapeAmount, 42},
        {pid::reverbType, 4}, {pid::reverbMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 36}, {pid::deesserAmount, 34}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("Lush Melodic Outro", "Hip-Hop & Trap", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 76}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 90}, {pid::eqHighCut, 15200},
        {pid::compCharacter, 1}, {pid::compAmount, 50},
        {pid::reverbType, 10}, {pid::reverbMix, 32}, {pid::reverbTime, 3.6f}, {pid::reverbTone, -24},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 18}, {pid::delayFeedback, 38}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 66}
    });

    // ==================== 7. R&B & POP (14) ====================
    add("Velvet Modern R&B", "R&B & Pop", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 84}, {pid::eqLowGain, 1.2f}, {pid::eqHighGain, 1.6f}, {pid::eqAir, 24},
        {pid::compCharacter, 1}, {pid::compAmount, 50}, {pid::glueAmount, 34}, {pid::tapeAmount, 26},
        {pid::reverbType, 8}, {pid::reverbMix, 21}, {pid::reverbTime, 2.1f}, {pid::reverbTone, -18},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Chart Radio Pop", "R&B & Pop", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 34}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 40},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 32},
        {pid::compCharacter, 0}, {pid::compAmount, 54}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 17}, {pid::reverbTime, 1.6f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 20}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("90s Neo-Soul Warmth", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 16}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 78}, {pid::eqHighCut, 15000}, {pid::eqLowGain, 1.8f},
        {pid::compCharacter, 3}, {pid::compAmount, 48}, {pid::glueAmount, 34}, {pid::tapeAmount, 32},
        {pid::reverbType, 11}, {pid::reverbMix, 19}, {pid::reverbTime, 1.8f}, {pid::reverbTone, -22}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Synthpop 80s Shine", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 40}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 34},
        {pid::compCharacter, 0}, {pid::compAmount, 54},
        {pid::reverbType, 5}, {pid::reverbMix, 24}, {pid::reverbTime, 2.3f},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 24}, {pid::fx2Type, 1}, {pid::fx2Amount, 20}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Intimate Bedroom Whisper", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::gateThreshold, -66}, {pid::gateAmount, 18},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 74}, {pid::eqLowGain, 2.0f}, {pid::eqAir, 28},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::glueAmount, 36},
        {pid::reverbType, 12}, {pid::reverbMix, 12}, {pid::reverbTime, 1.0f}, {pid::deesserAmount, 42}, {pid::inputGain, 1.6f}, {pid::outputGain, 0.8f}
    });
    add("Club House Vocal", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 48}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 120}, {pid::eqMidFreq, 2600}, {pid::eqMidGain, 2.0f}, {pid::eqHighGain, 2.4f},
        {pid::compCharacter, 5}, {pid::compAmount, 64}, {pid::glueAmount, 38},
        {pid::reverbType, 7}, {pid::reverbMix, 20}, {pid::reverbTime, 1.8f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14}, {pid::deesserAmount, 42}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Power Ballad Arena", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 84}, {pid::eqLowGain, 1.2f}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 26},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::glueAmount, 38},
        {pid::reverbType, 9}, {pid::reverbMix, 24}, {pid::reverbTime, 2.6f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12}, {pid::deesserAmount, 34}, {pid::inputGain, 1.6f}, {pid::outputGain, 0.8f}, {pid::delayDuck, 48}
    });
    add("Midnight Alt-R&B", "R&B & Pop", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 50}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 86}, {pid::eqHighCut, 15600}, {pid::eqAir, 22},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::tapeAmount, 28},
        {pid::reverbType, 2}, {pid::reverbMix, 25}, {pid::reverbTime, 2.6f}, {pid::reverbTone, -28},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 18}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("K-Pop Gloss Lead", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100}, {pid::deesserAmount, 44},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 108}, {pid::eqLowGain, -1.2f}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 36},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 38},
        {pid::reverbType, 3}, {pid::reverbMix, 17}, {pid::reverbTime, 1.6f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Afrobeats Sunlit", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 84}, {pid::eqHighGain, 1.8f},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::tapeAmount, 22},
        {pid::reverbType, 8}, {pid::reverbMix, 19}, {pid::reverbTime, 1.8f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 13}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Latin Urban Pop", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 58}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 28},
        {pid::compCharacter, 0}, {pid::compAmount, 58},
        {pid::reverbType, 1}, {pid::reverbMix, 17}, {pid::reverbTime, 1.6f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 12}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Sertanejo / Pop Ac\xc3\xbastico", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 28}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 86}, {pid::eqLowGain, 0.8f}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 24},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::glueAmount, 34},
        {pid::reverbType, 5}, {pid::reverbMix, 18}, {pid::reverbTime, 1.8f}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Fado Moderno Intimista", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 10}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 76}, {pid::eqLowGain, 1.4f}, {pid::eqAir, 20},
        {pid::compCharacter, 2}, {pid::compAmount, 36}, {pid::glueAmount, 26}, {pid::tapeAmount, 22},
        {pid::reverbType, 9}, {pid::reverbMix, 20}, {pid::reverbTime, 2.1f}, {pid::reverbTone, -10}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Bedroom Pop Dream", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 26}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 86}, {pid::eqHighCut, 15400},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::tapeAmount, 28},
        {pid::reverbType, 11}, {pid::reverbMix, 22}, {pid::reverbTime, 2.1f},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 18}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });

    // ==================== 8. ROCK, INDIE & ACOUSTIC (12) ====================
    add("Modern Pop-Rock Punch", "Rock, Indie & Acoustic", {
        {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 98}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 2.0f}, {pid::eqHighGain, 2.0f},
        {pid::compCharacter, 5}, {pid::compAmount, 64}, {pid::glueAmount, 38}, {pid::tapeAmount, 26},
        {pid::reverbType, 0}, {pid::reverbMix, 14}, {pid::reverbTime, 1.3f},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 16}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Alternative Grunge Grit", "Rock, Indie & Acoustic", {
        {pid::tuneOn, 0},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 102}, {pid::eqMidFreq, 2100}, {pid::eqMidGain, 2.4f},
        {pid::compCharacter, 5}, {pid::compAmount, 68}, {pid::tapeAmount, 34},
        {pid::reverbType, 4}, {pid::reverbMix, 13}, {pid::reverbTime, 1.1f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 13},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 28}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Indie Dream Chorus", "Rock, Indie & Acoustic", {
        {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 88}, {pid::eqHighCut, 15800},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::tapeAmount, 26},
        {pid::reverbType, 11}, {pid::reverbMix, 23}, {pid::reverbTime, 2.3f},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Acoustic Folk Singer", "Rock, Indie & Acoustic", {
        {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100}, {pid::deesserAmount, 26},
        {pid::eqCharacter, 0}, {pid::eqLowCut, 76}, {pid::eqLowGain, 1.2f}, {pid::eqHighGain, 1.5f}, {pid::eqAir, 20},
        {pid::compCharacter, 2}, {pid::compAmount, 38}, {pid::glueAmount, 28}, {pid::tapeAmount, 20},
        {pid::reverbType, 4}, {pid::reverbMix, 15}, {pid::reverbTime, 1.4f}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Metal Aggressive Front", "Rock, Indie & Acoustic", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 40},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 115}, {pid::eqMidFreq, 2600}, {pid::eqMidGain, 2.8f}, {pid::eqHighGain, 2.2f},
        {pid::compCharacter, 5}, {pid::compAmount, 74}, {pid::glueAmount, 42}, {pid::exciterAmount, 24},
        {pid::reverbType, 4}, {pid::reverbMix, 11}, {pid::reverbTime, 1.0f},
        {pid::fxOn, 1}, {pid::fx1Type, 6}, {pid::fx1Amount, 24}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Classic Rock Stadium", "Rock, Indie & Acoustic", {
        {pid::tuneOn, 0},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 88}, {pid::eqLowGain, 1.2f}, {pid::eqHighGain, 2.0f},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::tapeAmount, 32},
        {pid::reverbType, 13}, {pid::reverbMix, 21}, {pid::reverbTime, 2.3f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 12}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Lo-Fi Indie Garage", "Rock, Indie & Acoustic", {
        {pid::tuneOn, 0},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 130}, {pid::eqHighCut, 10800}, {pid::eqMidFreq, 1600}, {pid::eqMidGain, 2.2f},
        {pid::compCharacter, 4}, {pid::compAmount, 62},
        {pid::reverbType, 11}, {pid::reverbMix, 18}, {pid::reverbTime, 1.6f},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 40}, {pid::deesserAmount, 30}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("Country Warm Storyteller", "Rock, Indie & Acoustic", {
        {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 82}, {pid::eqLowGain, 1.0f}, {pid::eqHighGain, 1.6f},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::glueAmount, 34},
        {pid::reverbType, 0}, {pid::reverbMix, 16}, {pid::reverbTime, 1.6f}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Atmospheric Post-Rock", "Rock, Indie & Acoustic", {
        {pid::tuneRetuneSpeed, 28}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 88}, {pid::eqAir, 24},
        {pid::compCharacter, 1}, {pid::compAmount, 50},
        {pid::reverbType, 10}, {pid::reverbMix, 32}, {pid::reverbTime, 3.8f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 18}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 58}
    });
    add("Coldplay Stadium Anthem", "Rock, Indie & Acoustic", {
        {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 0}, {pid::eqLowCut, 88}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 26},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::glueAmount, 34},
        {pid::reverbType, 13}, {pid::reverbMix, 24}, {pid::reverbTime, 2.7f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 14}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Unplugged Live Session", "Rock, Indie & Acoustic", {
        {pid::tuneRetuneSpeed, 12}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 0}, {pid::eqLowCut, 82}, {pid::eqHighGain, 1.0f},
        {pid::compCharacter, 2}, {pid::compAmount, 34},
        {pid::reverbType, 4}, {pid::reverbMix, 14}, {pid::reverbTime, 1.3f}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Punk Raw Shout", "Rock, Indie & Acoustic", {
        {pid::tuneOn, 0},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 120}, {pid::eqMidFreq, 2600}, {pid::eqMidGain, 2.6f},
        {pid::compCharacter, 5}, {pid::compAmount, 72},
        {pid::reverbType, 4}, {pid::reverbMix, 9}, {pid::reverbTime, 0.7f},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 22}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });

    // ==================== 9. CREATIVE & LO-FI FX (11) ====================
    add("Telephone Filter", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 45}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 200}, {pid::eqHighCut, 8000},
        {pid::compCharacter, 5}, {pid::compAmount, 64},
        {pid::reverbType, 4}, {pid::reverbMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 10}, {pid::fx1Amount, 92}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, 2.4f}
    });
    add("Lo-Fi Vinyl Bedroom", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 110}, {pid::eqHighCut, 10500},
        {pid::compCharacter, 3}, {pid::compAmount, 52}, {pid::tapeAmount, 36},
        {pid::reverbType, 11}, {pid::reverbMix, 22}, {pid::reverbTime, 2.0f},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 65}, {pid::deesserAmount, 30}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("Wobble Cassette Memory", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 40}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 96}, {pid::eqHighCut, 12500},
        {pid::compCharacter, 2}, {pid::compAmount, 48},
        {pid::reverbType, 11}, {pid::reverbMix, 24}, {pid::reverbTime, 2.4f},
        {pid::fxOn, 1}, {pid::fx1Type, 3}, {pid::fx1Amount, 45}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Megaphone Drive", "Creative & Lo-Fi FX", {
        {pid::tuneOn, 0},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 220}, {pid::eqHighCut, 6500}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, 3.0f},
        {pid::compCharacter, 5}, {pid::compAmount, 72},
        {pid::reverbType, 4}, {pid::reverbMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 10}, {pid::fx1Amount, 68}, {pid::fx2Type, 6}, {pid::fx2Amount, 38}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, 2.4f}
    });
    add("Underwater 40 Filter", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 58}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 60}, {pid::eqHighCut, 6200}, {pid::eqLowGain, 2.5f}, {pid::eqHighGain, -4.0f}, {pid::eqAir, 0},
        {pid::compCharacter, 3}, {pid::compAmount, 52}, {pid::tapeAmount, 30},
        {pid::reverbType, 2}, {pid::reverbMix, 32}, {pid::reverbTime, 2.8f}, {pid::reverbTone, -65}, {pid::deesserAmount, 30}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("Dreamy Infinite Cloud", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 60}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 110}, {pid::eqAir, 26},
        {pid::compCharacter, 1}, {pid::compAmount, 50},
        {pid::reverbType, 10}, {pid::reverbMix, 42}, {pid::reverbTime, 4.8f}, {pid::reverbTone, -12},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 20}, {pid::delayFeedback, 45},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 36}, {pid::fx1PostSpace, 1}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 66}
    });
    add("80s Synth Chorus Dream", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 38}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 30},
        {pid::compCharacter, 0}, {pid::compAmount, 52},
        {pid::reverbType, 5}, {pid::reverbMix, 25}, {pid::reverbTime, 2.4f},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 46}, {pid::fx2Type, 1}, {pid::fx2Amount, 28}, {pid::deesserAmount, 42}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Psychedelic Phaser", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 45}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 96},
        {pid::compCharacter, 1}, {pid::compAmount, 52},
        {pid::reverbType, 2}, {pid::reverbMix, 24}, {pid::reverbTime, 2.5f},
        {pid::fxOn, 1}, {pid::fx1Type, 4}, {pid::fx1Amount, 56}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Sparkle Angel Choir", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 55}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 2}, {pid::tuneBendMix, 26},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 110}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 52},
        {pid::reverbType, 6}, {pid::reverbMix, 32}, {pid::reverbTime, 3.0f},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 30}, {pid::deesserAmount, 42}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Sub-Bass Monster Layer", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 75}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 50}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -3.5f}, {pid::tuneBendMix, 55},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 65}, {pid::eqLowGain, 2.0f},
        {pid::compCharacter, 4}, {pid::compAmount, 60},
        {pid::reverbType, 2}, {pid::reverbMix, 22}, {pid::reverbTime, 2.2f}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Warm Saturation Crush", "Creative & Lo-Fi FX", {
        {pid::tuneRetuneSpeed, 40}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 98}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, 2.0f},
        {pid::compCharacter, 5}, {pid::compAmount, 68}, {pid::tapeAmount, 45},
        {pid::reverbType, 4}, {pid::reverbMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 42}, {pid::deesserAmount, 34}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });

    // ==================== 10. MODERN ARTISTS (JVKE, BRYANT BARNES & MORE) (+18) ====================
    add("JVKE - Golden Hour Ethereal", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 36}, {pid::tuneHumanize, 54}, {pid::tuneFlexTune, 34}, {pid::tuneVibrato, 72}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 1.0f}, {pid::tuneBendMix, 16},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 2}, {pid::eqLowCut, 92}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 34},
        {pid::compCharacter, 1}, {pid::compAmount, 54}, {pid::glueAmount, 36}, {pid::exciterAmount, 22},
        {pid::reverbType, 6}, {pid::reverbMix, 28}, {pid::reverbTime, 2.8f}, {pid::spaceDuck, 52},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 15}, {pid::delayFeedback, 34},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 24}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("JVKE - Falling In Love Pop", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 48}, {pid::tuneHumanize, 44}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 62}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 1}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 32},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 38}, {pid::exciterAmount, 24},
        {pid::reverbType, 7}, {pid::reverbMix, 21}, {pid::reverbTime, 1.9f}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 26}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("JVKE & Charlie Puth - Crisp Pop", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 52}, {pid::tuneHumanize, 42}, {pid::tuneFlexTune, 28}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 2}, {pid::eqLowCut, 98}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.4f}, {pid::eqHighGain, 2.5f}, {pid::eqAir, 30},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::glueAmount, 40},
        {pid::reverbType, 5}, {pid::reverbMix, 17}, {pid::reverbTime, 1.6f}, {pid::spaceDuck, 48},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 12}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Bryant Barnes - Rather Pretend Soul", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 38}, {pid::tuneHumanize, 56}, {pid::tuneFlexTune, 38}, {pid::tuneVibrato, 74}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 3}, {pid::eqLowCut, 76}, {pid::eqHighCut, 15800}, {pid::eqLowGain, 1.4f}, {pid::eqHighGain, 1.0f}, {pid::eqAir, 18},
        {pid::compCharacter, 1}, {pid::compAmount, 50}, {pid::glueAmount, 34}, {pid::tapeAmount, 28},
        {pid::reverbType, 2}, {pid::reverbMix, 26}, {pid::reverbTime, 2.7f}, {pid::reverbTone, -28}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12}, {pid::delayTone, -42},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 18}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Bryant Barnes - Nocturnal R&B", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 44}, {pid::tuneHumanize, 50}, {pid::tuneFlexTune, 34}, {pid::tuneVibrato, 70}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 7}, {pid::eqLowCut, 82}, {pid::eqHighCut, 15200}, {pid::eqLowGain, 1.2f}, {pid::eqAir, 24},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::glueAmount, 32}, {pid::tapeAmount, 24},
        {pid::reverbType, 8}, {pid::reverbMix, 24}, {pid::reverbTime, 2.4f}, {pid::reverbTone, -22}, {pid::spaceDuck, 44},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("d4vd - Romantic Homicide Indie", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 62}, {pid::tuneFlexTune, 42}, {pid::tuneVibrato, 76}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 98}, {pid::eqHighCut, 13200}, {pid::eqMidFreq, 1300}, {pid::eqMidGain, 1.4f},
        {pid::compCharacter, 3}, {pid::compAmount, 54}, {pid::tapeAmount, 34},
        {pid::reverbType, 2}, {pid::reverbMix, 33}, {pid::reverbTime, 3.2f}, {pid::reverbTone, -32}, {pid::spaceDuck, 45},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 32}, {pid::deesserAmount, 34}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("sombr - Undressed Alt-Indie", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 26}, {pid::tuneHumanize, 64}, {pid::tuneFlexTune, 46}, {pid::tuneVibrato, 80}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 6}, {pid::eqLowCut, 88}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 24},
        {pid::compCharacter, 0}, {pid::compAmount, 52}, {pid::glueAmount, 36},
        {pid::reverbType, 8}, {pid::reverbMix, 24}, {pid::reverbTime, 2.3f}, {pid::spaceDuck, 44},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::deesserAmount, 34}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Myles Smith - Stargazing Folk Pop", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 50}, {pid::tuneVibrato, 82}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 0}, {pid::eqLowCut, 80}, {pid::eqLowGain, 1.0f}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 22},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::glueAmount, 36},
        {pid::reverbType, 9}, {pid::reverbMix, 22}, {pid::reverbTime, 2.4f}, {pid::spaceDuck, 45}, {pid::deesserAmount, 34}, {pid::inputGain, 1.6f}, {pid::outputGain, 0.8f}
    });
    add("Feid - Medallo Melodic", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 66}, {pid::tuneHumanize, 28}, {pid::tuneFlexTune, 18}, {pid::tuneVibrato, 42}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 1}, {pid::eqLowCut, 98}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 28},
        {pid::compCharacter, 0}, {pid::compAmount, 62}, {pid::glueAmount, 36},
        {pid::reverbType, 5}, {pid::reverbMix, 19}, {pid::reverbTime, 1.7f}, {pid::spaceDuck, 50},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 15}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Rauw Alejandro - Saturno Neo-Perreo", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 32}, {pid::tuneFlexTune, 22}, {pid::tuneVibrato, 46}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 6}, {pid::eqLowCut, 102}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 32},
        {pid::compCharacter, 4}, {pid::compAmount, 62},
        {pid::reverbType, 5}, {pid::reverbMix, 20}, {pid::reverbTime, 1.8f}, {pid::spaceDuck, 48},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 9}, {pid::delayMix, 14},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 24}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Ninho / Gims - Rap Pop FR", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 60}, {pid::tuneHumanize, 34}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 48}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 1}, {pid::eqLowCut, 96}, {pid::eqMidFreq, 2500}, {pid::eqMidGain, 1.5f}, {pid::eqHighGain, 2.0f},
        {pid::compCharacter, 4}, {pid::compAmount, 64}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.4f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 13}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Teto / WIU - Trap BR Melodic", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 76}, {pid::tuneHumanize, 20}, {pid::tuneFlexTune, 14}, {pid::tuneVibrato, 34}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 1}, {pid::eqLowCut, 98}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 28},
        {pid::compCharacter, 4}, {pid::compAmount, 64},
        {pid::reverbType, 2}, {pid::reverbMix, 21}, {pid::reverbTime, 2.1f}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 15}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("T-Rex / WBG - Hip-Hop PT", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 46}, {pid::tuneFlexTune, 32}, {pid::tuneVibrato, 60}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 2}, {pid::eqLowCut, 92}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.4f}, {pid::eqHighGain, 1.8f},
        {pid::compCharacter, 0}, {pid::compAmount, 62}, {pid::tapeAmount, 18},
        {pid::reverbType, 4}, {pid::reverbMix, 13}, {pid::reverbTime, 1.2f}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Daft Punk - Vocoder Synth Pop", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 94}, {pid::tuneHumanize, 6}, {pid::tuneFlexTune, 4}, {pid::tuneVibrato, 12}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 1}, {pid::eqLowCut, 105}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 24},
        {pid::compCharacter, 4}, {pid::compAmount, 68},
        {pid::reverbType, 3}, {pid::reverbMix, 18}, {pid::reverbTime, 1.5f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 28}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 48}
    });
    add("Laufey - Jazz Velvet Bossa", "Artists - Female", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 10}, {pid::tuneHumanize, 82}, {pid::tuneFlexTune, 64}, {pid::tuneVibrato, 92}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 30}, {pid::eqCharacter, 5}, {pid::eqLowCut, 74}, {pid::eqHighCut, 15400}, {pid::eqLowGain, 1.6f}, {pid::eqHighGain, 0.8f},
        {pid::compCharacter, 3}, {pid::compAmount, 34}, {pid::tapeAmount, 30},
        {pid::reverbType, 8}, {pid::reverbMix, 18}, {pid::reverbTime, 1.7f}, {pid::reverbTone, -22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Chappell Roan - Pink Pony Synth", "Artists - Female", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 28}, {pid::tuneHumanize, 58}, {pid::tuneFlexTune, 42}, {pid::tuneVibrato, 78}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 6}, {pid::eqLowCut, 98}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 56}, {pid::glueAmount, 40},
        {pid::reverbType, 7}, {pid::reverbMix, 23}, {pid::reverbTime, 2.1f}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("ROSAL\xc3\x8d" "A - Motomami Avant Pop", "Artists - Female", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 46}, {pid::tuneHumanize, 42}, {pid::tuneFlexTune, 28}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 44}, {pid::eqCharacter, 2}, {pid::eqLowCut, 104}, {pid::eqMidFreq, 2700}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 30},
        {pid::compCharacter, 5}, {pid::compAmount, 64},
        {pid::reverbType, 1}, {pid::reverbMix, 15}, {pid::reverbTime, 1.3f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}
    });
    add("Gigi Perez - Sailor Song Indie", "Artists - Female", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 16}, {pid::tuneHumanize, 74}, {pid::tuneFlexTune, 56}, {pid::tuneVibrato, 86}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 0}, {pid::eqLowCut, 82}, {pid::eqLowGain, 0.8f}, {pid::eqHighGain, 1.4f}, {pid::eqAir, 18},
        {pid::compCharacter, 2}, {pid::compAmount, 44}, {pid::tapeAmount, 22},
        {pid::reverbType, 8}, {pid::reverbMix, 22}, {pid::reverbTime, 2.1f}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });

    // ==================== 11. ARTIST ERAS (22 CLASSIC & MODERN ALBUM ERAS) ====================
    add("The Weeknd - 2011 House Of Balloons", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 34}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 3}, {pid::eqLowCut, 86}, {pid::eqHighCut, 15200}, {pid::eqLowGain, 1.2f},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::tapeAmount, 32},
        {pid::reverbType, 2}, {pid::reverbMix, 34}, {pid::reverbTime, 3.6f}, {pid::reverbTone, -30}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 20}, {pid::delayFeedback, 38},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 24}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 66}
    });
    add("The Weeknd - 2016 Starboy Crisp", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 48}, {pid::tuneHumanize, 44}, {pid::tuneFlexTune, 28}, {pid::tuneVibrato, 60}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 6}, {pid::eqLowCut, 98}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 32},
        {pid::compCharacter, 0}, {pid::compAmount, 62}, {pid::glueAmount, 38},
        {pid::reverbType, 1}, {pid::reverbMix, 17}, {pid::reverbTime, 1.6f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("The Weeknd - 2020 After Hours Neon", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 48}, {pid::tuneFlexTune, 32}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 34},
        {pid::compCharacter, 1}, {pid::compAmount, 56}, {pid::glueAmount, 40},
        {pid::reverbType, 7}, {pid::reverbMix, 26}, {pid::reverbTime, 2.6f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 26}, {pid::fx2Type, 1}, {pid::fx2Amount, 20}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Drake - 2011 Take Care Underwater", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 40}, {pid::tuneHumanize, 50}, {pid::tuneFlexTune, 34}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 76}, {pid::eqHighCut, 8800}, {pid::eqLowGain, 2.0f}, {pid::eqHighGain, -2.5f},
        {pid::compCharacter, 3}, {pid::compAmount, 54}, {pid::tapeAmount, 32},
        {pid::reverbType, 2}, {pid::reverbMix, 28}, {pid::reverbTime, 2.8f}, {pid::reverbTone, -45}, {pid::spaceDuck, 44}, {pid::deesserAmount, 30}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("Drake - 2015 IYRTITL Dry Punch", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 56}, {pid::tuneFlexTune, 38}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 3}, {pid::eqLowCut, 92}, {pid::eqLowGain, 1.0f}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.5f},
        {pid::compCharacter, 4}, {pid::compAmount, 66}, {pid::glueAmount, 36},
        {pid::reverbType, 12}, {pid::reverbMix, 9}, {pid::reverbTime, 0.8f},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 20}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Drake - 2023 FATD Gloss", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 44}, {pid::tuneHumanize, 46}, {pid::tuneFlexTune, 32}, {pid::tuneVibrato, 62}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 3}, {pid::eqLowCut, 88}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 24},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::tapeAmount, 22},
        {pid::reverbType, 8}, {pid::reverbMix, 19}, {pid::reverbTime, 1.9f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Travis Scott - 2015 Rodeo Raw Auto", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 88}, {pid::tuneHumanize, 12}, {pid::tuneFlexTune, 8}, {pid::tuneVibrato, 20}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 7}, {pid::eqLowCut, 96}, {pid::eqMidFreq, 1800}, {pid::eqMidGain, 1.6f}, {pid::eqHighGain, 1.8f},
        {pid::compCharacter, 4}, {pid::compAmount, 68},
        {pid::reverbType, 2}, {pid::reverbMix, 24}, {pid::reverbTime, 2.4f}, {pid::reverbTone, -26}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 16},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 24}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 58}
    });
    add("Travis Scott - 2018 Astroworld Psyche", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 84}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 24}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 1}, {pid::eqLowCut, 92}, {pid::eqLowGain, 1.0f}, {pid::eqHighGain, 1.6f}, {pid::eqAir, 26},
        {pid::compCharacter, 4}, {pid::compAmount, 64}, {pid::tapeAmount, 24},
        {pid::reverbType, 2}, {pid::reverbMix, 33}, {pid::reverbTime, 3.2f}, {pid::reverbTone, -28}, {pid::spaceDuck, 50},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 18}, {pid::delayFeedback, 38},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 26}, {pid::fx2Type, 1}, {pid::fx2Amount, 22}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}, {pid::delayDuck, 66}
    });
    add("Kanye West - 2008 808s Heartbreak", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 92}, {pid::tuneHumanize, 8}, {pid::tuneFlexTune, 5}, {pid::tuneVibrato, 14}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 4}, {pid::eqLowCut, 90}, {pid::eqHighGain, 1.6f}, {pid::eqAir, 18},
        {pid::compCharacter, 4}, {pid::compAmount, 60},
        {pid::reverbType, 3}, {pid::reverbMix, 28}, {pid::reverbTime, 2.7f}, {pid::spaceDuck, 44},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 14}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Kanye West - 2016 TLOP Raw Grit", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 28}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 5}, {pid::eqLowCut, 96}, {pid::eqMidFreq, 2100}, {pid::eqMidGain, 2.0f},
        {pid::compCharacter, 5}, {pid::compAmount, 70}, {pid::tapeAmount, 30},
        {pid::reverbType, 1}, {pid::reverbMix, 14}, {pid::reverbTime, 1.3f},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 26}, {pid::inputGain, 1.8f}, {pid::outputGain, -1.2f}
    });
    add("Justin Bieber - 2015 Purpose Gloss", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 46}, {pid::tuneHumanize, 44}, {pid::tuneFlexTune, 28}, {pid::tuneVibrato, 62}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 2}, {pid::eqLowCut, 98}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 54}, {pid::glueAmount, 36},
        {pid::reverbType, 9}, {pid::reverbMix, 21}, {pid::reverbTime, 2.0f}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Justin Bieber - 2021 Justice Warm Pop", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 34}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 0}, {pid::eqLowCut, 88}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 26},
        {pid::compCharacter, 2}, {pid::compAmount, 50}, {pid::glueAmount, 34},
        {pid::reverbType, 8}, {pid::reverbMix, 20}, {pid::reverbTime, 2.0f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 13}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Post Malone - 2016 Stoney Melodic", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 68}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 3}, {pid::eqLowCut, 92}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 24},
        {pid::compCharacter, 1}, {pid::compAmount, 58}, {pid::glueAmount, 38},
        {pid::reverbType, 13}, {pid::reverbMix, 28}, {pid::reverbTime, 2.8f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 28}, {pid::fx2Type, 1}, {pid::fx2Amount, 24}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Post Malone - 2024 Country Warmth", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 26}, {pid::tuneHumanize, 64}, {pid::tuneFlexTune, 46}, {pid::tuneVibrato, 78}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 5}, {pid::eqLowCut, 82}, {pid::eqLowGain, 1.2f}, {pid::eqHighGain, 1.5f},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::tapeAmount, 28},
        {pid::reverbType, 4}, {pid::reverbMix, 17}, {pid::reverbTime, 1.6f}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Billie Eilish - 2019 WWAFA Dark Whisper", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 78}, {pid::tuneFlexTune, 58}, {pid::tuneVibrato, 88}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 46}, {pid::gateThreshold, -64}, {pid::gateAmount, 42},
        {pid::eqCharacter, 3}, {pid::eqLowCut, 66}, {pid::eqHighCut, 14200}, {pid::eqLowGain, 2.2f}, {pid::eqAir, 14},
        {pid::compCharacter, 1}, {pid::compAmount, 52},
        {pid::reverbType, 12}, {pid::reverbMix, 8}, {pid::reverbTime, 0.7f}, {pid::inputGain, 1.6f}, {pid::outputGain, 0.8f}
    });
    add("Billie Eilish - 2024 HMHAS Cinema", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 74}, {pid::tuneFlexTune, 54}, {pid::tuneVibrato, 86}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 1}, {pid::eqLowCut, 76}, {pid::eqLowGain, 1.4f}, {pid::eqAir, 26},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::glueAmount, 36},
        {pid::reverbType, 8}, {pid::reverbMix, 30}, {pid::reverbTime, 3.0f}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 20}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Taylor Swift - 2020 Folklore Intimate", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 76}, {pid::tuneFlexTune, 58}, {pid::tuneVibrato, 86}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 0}, {pid::eqLowCut, 82}, {pid::eqHighCut, 16500}, {pid::eqLowGain, 1.0f}, {pid::eqHighGain, 1.2f},
        {pid::compCharacter, 2}, {pid::compAmount, 42}, {pid::tapeAmount, 22},
        {pid::reverbType, 4}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f}, {pid::inputGain, 1.6f}, {pid::outputGain, 0.8f}
    });
    add("Taylor Swift - 2022 Midnights Dream", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 28}, {pid::tuneHumanize, 58}, {pid::tuneFlexTune, 42}, {pid::tuneVibrato, 76}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 6}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 52},
        {pid::reverbType, 7}, {pid::reverbMix, 24}, {pid::reverbTime, 2.4f}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("Juice WRLD - 2018 GBGR Raw Emo", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 78}, {pid::tuneHumanize, 18}, {pid::tuneFlexTune, 12}, {pid::tuneVibrato, 28}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 1}, {pid::eqLowCut, 92}, {pid::eqHighGain, 2.0f}, {pid::eqAir, 24},
        {pid::compCharacter, 0}, {pid::compAmount, 62},
        {pid::reverbType, 2}, {pid::reverbMix, 27}, {pid::reverbTime, 2.6f}, {pid::spaceDuck, 44},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 18}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 58}
    });
    add("Juice WRLD - 2020 LND Polished", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 72}, {pid::tuneHumanize, 22}, {pid::tuneFlexTune, 16}, {pid::tuneVibrato, 34}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 2}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 30},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::glueAmount, 38},
        {pid::reverbType, 5}, {pid::reverbMix, 24}, {pid::reverbTime, 2.2f}, {pid::spaceDuck, 48},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 18}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}, {pid::delayDuck, 48}
    });
    add("SZA - 2017 Ctrl Raw Alt-R&B", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 24}, {pid::tuneHumanize, 64}, {pid::tuneFlexTune, 46}, {pid::tuneVibrato, 78}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 5}, {pid::eqLowCut, 86}, {pid::eqHighCut, 14500}, {pid::eqLowGain, 1.2f},
        {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::tapeAmount, 28},
        {pid::reverbType, 8}, {pid::reverbMix, 24}, {pid::reverbTime, 2.3f}, {pid::reverbTone, -24},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 22}, {pid::inputGain, 1.2f}, {pid::outputGain, 1.6f}
    });
    add("Frank Ocean - 2012 Channel Orange", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 70}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 3}, {pid::eqLowCut, 80}, {pid::eqHighCut, 15200}, {pid::eqLowGain, 1.6f}, {pid::eqHighGain, 1.2f},
        {pid::compCharacter, 1}, {pid::compAmount, 46}, {pid::tapeAmount, 30},
        {pid::reverbType, 1}, {pid::reverbMix, 19}, {pid::reverbTime, 1.8f}, {pid::reverbTone, -14}, {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });

    // ==================== 12. PRO UTILITY & SPECIAL LAYERS (+5) ====================
    add("Podcast / Broadcast Voice Pro", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 38}, {pid::gateThreshold, -54}, {pid::gateAmount, 48},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 88}, {pid::eqLowGain, 1.6f}, {pid::eqHighGain, 1.6f}, {pid::eqAir, 14},
        {pid::compCharacter, 0}, {pid::compAmount, 54}, {pid::glueAmount, 32},
        {pid::reverbType, 12}, {pid::reverbMix, 4}, {pid::reverbTime, 0.5f}, {pid::inputGain, 1.5f}, {pid::outputGain, 1.2f}
    });
    add("ASMR Ultra-Close Binaural", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 48}, {pid::gateAmount, 0},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 68}, {pid::eqLowGain, 1.2f}, {pid::eqHighGain, 2.8f}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 48},
        {pid::reverbType, 12}, {pid::reverbMix, 6}, {pid::reverbTime, 0.7f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 28}, {pid::inputGain, 1.6f}, {pid::outputGain, 0.8f}
    });
    add("BGV - Bryant / Weeknd Falsetto", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 48}, {pid::tuneHumanize, 44}, {pid::tuneFlexTune, 30}, {pid::tuneVibrato, 62}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 1.5f}, {pid::tuneBendMix, 28},
        {pid::deesserAmount, 48}, {pid::eqCharacter, 1}, {pid::eqLowCut, 145}, {pid::eqMidFreq, 1750}, {pid::eqMidGain, -3.2f}, {pid::eqAir, 26},
        {pid::compCharacter, 1}, {pid::compAmount, 60}, {pid::glueAmount, 44},
        {pid::reverbType, 8}, {pid::reverbMix, 33}, {pid::reverbTime, 3.1f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 42}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });
    add("Octave Demon Ad-Lib (-1 Oct)", "Creative & Lo-Fi FX", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 80}, {pid::tuneHumanize, 20}, {pid::tuneFlexTune, 14}, {pid::tuneVibrato, 34}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -4.5f}, {pid::tuneBendMix, 78},
        {pid::eqCharacter, 5}, {pid::eqLowCut, 60}, {pid::eqLowGain, 2.4f},
        {pid::compCharacter, 5}, {pid::compAmount, 68},
        {pid::reverbType, 2}, {pid::reverbMix, 26}, {pid::reverbTime, 2.5f}, {pid::spaceDuck, 42},
        {pid::fxOn, 1}, {pid::fx1Type, 6}, {pid::fx1Amount, 36}, {pid::deesserAmount, 34}, {pid::inputGain, 0.6f}, {pid::outputGain, -2.8f}
    });
    add("Angel Falsetto Choir (+1 Oct)", "Creative & Lo-Fi FX", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 58}, {pid::tuneHumanize, 36}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 52}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 2.5f}, {pid::tuneBendMix, 42},
        {pid::deesserAmount, 44}, {pid::eqCharacter, 6}, {pid::eqLowCut, 120}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 54},
        {pid::reverbType, 6}, {pid::reverbMix, 34}, {pid::reverbTime, 3.2f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 36}, {pid::inputGain, 0.5f}, {pid::outputGain, -3.2f}
    });

    // ==================== 13. V5.0 NEW ARTISTS, ERAS & ARTIST BGVs (+60 -> 255 TOTAL) ====================
    // The Neighbourhood & Michael Jackson signatures + modern/classic icons (20)
    add("The Neighbourhood - Sweater Weather Indie", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 34}, {pid::tuneHumanize, 58}, {pid::tuneFlexTune, 42}, {pid::tuneVibrato, 76}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 7}, {pid::eqLowCut, 86}, {pid::eqHighCut, 15200}, {pid::eqLowGain, 1.4f}, {pid::eqHighGain, 1.0f}, {pid::eqAir, 18},
        {pid::compCharacter, 3}, {pid::compAmount, 54}, {pid::glueAmount, 36}, {pid::tapeAmount, 32},
        {pid::reverbType, 2}, {pid::reverbMix, 27}, {pid::reverbTime, 2.8f}, {pid::reverbTone, -28}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 7}, {pid::delayMix, 14}, {pid::delayFeedback, 32}, {pid::delayTone, -35}, {pid::delayDuck, 56},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22}, {pid::fx2Type, 7}, {pid::fx2Amount, 24},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.4f}
    });
    add("The Neighbourhood - Daddy Issues Dream", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 38}, {pid::tuneHumanize, 54}, {pid::tuneFlexTune, 38}, {pid::tuneVibrato, 72}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 5}, {pid::eqLowCut, 82}, {pid::eqHighCut, 14400}, {pid::eqLowGain, 1.8f}, {pid::eqMidFreq, 1200}, {pid::eqMidGain, 1.2f},
        {pid::compCharacter, 1}, {pid::compAmount, 50}, {pid::glueAmount, 38}, {pid::tapeAmount, 34},
        {pid::reverbType, 2}, {pid::reverbMix, 33}, {pid::reverbTime, 3.4f}, {pid::reverbTone, -34}, {pid::spaceDuck, 50},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 17}, {pid::delayFeedback, 36}, {pid::delayTone, -42}, {pid::delayDuck, 64},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 26}, {pid::fx2Type, 1}, {pid::fx2Amount, 24},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.5f}
    });
    add("The Neighbourhood - Softcore Synth Noir", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 44}, {pid::tuneHumanize, 48}, {pid::tuneFlexTune, 32}, {pid::tuneVibrato, 66}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 3}, {pid::eqLowCut, 92}, {pid::eqHighCut, 15800}, {pid::eqHighGain, 1.4f}, {pid::eqAir, 22},
        {pid::compCharacter, 4}, {pid::compAmount, 58}, {pid::glueAmount, 36}, {pid::tapeAmount, 28},
        {pid::reverbType, 8}, {pid::reverbMix, 28}, {pid::reverbTime, 2.9f}, {pid::reverbTone, -24}, {pid::spaceDuck, 48},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 15}, {pid::delayDuck, 58},
        {pid::fxOn, 1}, {pid::fx1Type, 3}, {pid::fx1Amount, 16}, {pid::fx2Type, 1}, {pid::fx2Amount, 26},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.4f}
    });
    add("Michael Jackson - Thriller 1982 Lead", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 16}, {pid::tuneHumanize, 74}, {pid::tuneFlexTune, 56}, {pid::tuneVibrato, 88}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 2}, {pid::eqLowCut, 96}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 2.2f}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 28},
        {pid::compCharacter, 5}, {pid::compAmount, 56}, {pid::glueAmount, 36}, {pid::tapeAmount, 24}, {pid::exciterAmount, 22},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f}, {pid::spaceDuck, 44},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 12}, {pid::delayDuck, 52},
        {pid::inputGain, 1.4f}, {pid::outputGain, 0.4f}
    });
    add("Michael Jackson - Bad 1987 Grit", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 76}, {pid::tuneFlexTune, 58}, {pid::tuneVibrato, 88}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 7}, {pid::eqLowCut, 105}, {pid::eqMidFreq, 2800}, {pid::eqMidGain, 2.6f}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 30},
        {pid::compCharacter, 5}, {pid::compAmount, 64}, {pid::glueAmount, 40}, {pid::tapeAmount, 28}, {pid::exciterAmount, 26},
        {pid::reverbType, 7}, {pid::reverbMix, 18}, {pid::reverbTime, 1.7f}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 11}, {pid::delayDuck, 56},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 18},
        {pid::inputGain, 1.6f}, {pid::outputGain, -0.4f}
    });
    add("Michael Jackson - Billie Jean Tight", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 15}, {pid::tuneHumanize, 76}, {pid::tuneFlexTune, 56}, {pid::tuneVibrato, 90}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 3}, {pid::eqLowCut, 100}, {pid::eqMidFreq, 2200}, {pid::eqMidGain, 2.0f}, {pid::eqHighGain, 2.0f}, {pid::eqAir, 24},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 38}, {pid::tapeAmount, 26},
        {pid::reverbType, 12}, {pid::reverbMix, 10}, {pid::reverbTime, 0.85f}, {pid::spaceDuck, 38},
        {pid::inputGain, 1.4f}, {pid::outputGain, 0.6f}
    });
    add("Arctic Monkeys - AM Velvet Rock", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 16}, {pid::tuneHumanize, 74}, {pid::tuneFlexTune, 54}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 5}, {pid::eqLowCut, 88}, {pid::eqLowGain, 1.6f}, {pid::eqMidFreq, 1600}, {pid::eqMidGain, 1.8f}, {pid::eqHighCut, 15400},
        {pid::compCharacter, 5}, {pid::compAmount, 62}, {pid::glueAmount, 36}, {pid::tapeAmount, 38},
        {pid::reverbType, 11}, {pid::reverbMix, 20}, {pid::reverbTime, 1.9f}, {pid::reverbTone, -24}, {pid::spaceDuck, 42},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 16}, {pid::delayTone, -40}, {pid::delayDuck, 52},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 20},
        {pid::inputGain, 1.6f}, {pid::outputGain, -0.6f}
    });
    add("PARTYNEXTDOOR - Nocturnal OVO", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 56}, {pid::tuneHumanize, 36}, {pid::tuneFlexTune, 24}, {pid::tuneVibrato, 52}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 3}, {pid::eqLowCut, 80}, {pid::eqHighCut, 13800}, {pid::eqLowGain, 1.6f}, {pid::eqAir, 16},
        {pid::compCharacter, 1}, {pid::compAmount, 54}, {pid::glueAmount, 38}, {pid::tapeAmount, 30},
        {pid::reverbType, 2}, {pid::reverbMix, 29}, {pid::reverbTime, 2.9f}, {pid::reverbTone, -36}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 16}, {pid::delayTone, -45}, {pid::delayDuck, 62},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22},
        {pid::inputGain, 1.0f}, {pid::outputGain, 0.5f}
    });
    add("Tame Impala - Currents Psychedelic", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 70}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 5}, {pid::eqLowCut, 92}, {pid::eqHighCut, 16200}, {pid::eqHighGain, 1.4f}, {pid::eqAir, 24},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::tapeAmount, 36},
        {pid::reverbType, 10}, {pid::reverbMix, 34}, {pid::reverbTime, 3.6f}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 18}, {pid::delayFeedback, 42}, {pid::delayDuck, 60},
        {pid::fxOn, 1}, {pid::fx1Type, 4}, {pid::fx1Amount, 34}, {pid::fx2Type, 2}, {pid::fx2Amount, 22},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.3f}
    });
    add("Noah Kahan - Stick Season Folk", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 16}, {pid::tuneHumanize, 76}, {pid::tuneFlexTune, 58}, {pid::tuneVibrato, 88}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 32}, {pid::eqCharacter, 3}, {pid::eqLowCut, 78}, {pid::eqLowGain, 1.4f}, {pid::eqHighGain, 1.4f}, {pid::eqAir, 18},
        {pid::compCharacter, 2}, {pid::compAmount, 44}, {pid::glueAmount, 34}, {pid::tapeAmount, 28},
        {pid::reverbType, 8}, {pid::reverbMix, 20}, {pid::reverbTime, 2.0f}, {pid::spaceDuck, 40},
        {pid::inputGain, 1.4f}, {pid::outputGain, 0.7f}
    });
    add("Dave - Psychodrama UK Storytelling", "Artists - Male", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 38}, {pid::gateThreshold, -55}, {pid::gateAmount, 40},
        {pid::eqCharacter, 2}, {pid::eqLowCut, 88}, {pid::eqLowGain, 1.2f}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.6f}, {pid::eqHighGain, 1.6f},
        {pid::compCharacter, 4}, {pid::compAmount, 62}, {pid::glueAmount, 38}, {pid::tapeAmount, 22},
        {pid::reverbType, 4}, {pid::reverbMix, 11}, {pid::reverbTime, 1.0f}, {pid::spaceDuck, 38},
        {pid::inputGain, 1.5f}, {pid::outputGain, 0.4f}
    });
    add("Daniel Caesar - Freudian Neo-Soul", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 72}, {pid::tuneFlexTune, 54}, {pid::tuneVibrato, 86}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 5}, {pid::eqLowCut, 76}, {pid::eqHighCut, 16000}, {pid::eqLowGain, 1.8f}, {pid::eqAir, 20},
        {pid::compCharacter, 1}, {pid::compAmount, 46}, {pid::glueAmount, 34}, {pid::tapeAmount, 30},
        {pid::reverbType, 8}, {pid::reverbMix, 23}, {pid::reverbTime, 2.3f}, {pid::reverbTone, -18}, {pid::spaceDuck, 44},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 20},
        {pid::inputGain, 1.3f}, {pid::outputGain, 0.6f}
    });
    add("Giveon - Deep Baritone Silk", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneVoiceType, 3}, {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 74}, {pid::tuneFlexTune, 54}, {pid::tuneVibrato, 88}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 3}, {pid::eqLowCut, 64}, {pid::eqLowGain, 2.2f}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.4f}, {pid::eqAir, 18},
        {pid::compCharacter, 3}, {pid::compAmount, 48}, {pid::glueAmount, 34}, {pid::tapeAmount, 32},
        {pid::reverbType, 9}, {pid::reverbMix, 22}, {pid::reverbTime, 2.2f}, {pid::spaceDuck, 44},
        {pid::inputGain, 1.3f}, {pid::outputGain, 0.6f}
    });
    add("Kendrick Lamar - GNX West Coast Punch", "Artists - Male", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 38}, {pid::gateThreshold, -54}, {pid::gateAmount, 42},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 96}, {pid::eqMidFreq, 2600}, {pid::eqMidGain, 2.0f}, {pid::eqHighGain, 1.8f},
        {pid::compCharacter, 5}, {pid::compAmount, 68}, {pid::glueAmount, 38}, {pid::tapeAmount, 24},
        {pid::reverbType, 12}, {pid::reverbMix, 8}, {pid::reverbTime, 0.7f},
        {pid::inputGain, 1.8f}, {pid::outputGain, -0.6f}
    });
    add("Mac Miller - Swimming Lo-Fi Warmth", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 50}, {pid::tuneVibrato, 82}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 32}, {pid::eqCharacter, 5}, {pid::eqLowCut, 78}, {pid::eqHighCut, 14800}, {pid::eqLowGain, 1.8f}, {pid::eqAir, 14},
        {pid::compCharacter, 3}, {pid::compAmount, 50}, {pid::tapeAmount, 36},
        {pid::reverbType, 11}, {pid::reverbMix, 19}, {pid::reverbTime, 1.9f}, {pid::reverbTone, -22}, {pid::spaceDuck, 42},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.7f}
    });
    add("Cigarettes After Sex - Ambient Whisper", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 70}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 82}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 5}, {pid::eqLowCut, 76}, {pid::eqHighCut, 13800}, {pid::eqLowGain, 1.4f},
        {pid::compCharacter, 2}, {pid::compAmount, 46}, {pid::tapeAmount, 32},
        {pid::reverbType, 10}, {pid::reverbMix, 38}, {pid::reverbTime, 4.2f}, {pid::reverbTone, -32}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22},
        {pid::inputGain, 1.5f}, {pid::outputGain, 0.6f}
    });
    add("Conan Gray - Superache Dream Pop", "Artists - Male", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 34}, {pid::tuneHumanize, 56}, {pid::tuneFlexTune, 40}, {pid::tuneVibrato, 74}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 6}, {pid::eqLowCut, 92}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 54}, {pid::glueAmount, 38},
        {pid::reverbType, 7}, {pid::reverbMix, 26}, {pid::reverbTime, 2.5f}, {pid::spaceDuck, 48},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14}, {pid::delayDuck, 56},
        {pid::inputGain, 1.1f}, {pid::outputGain, 0.4f}
    });
    add("The Marias - Submarine Dreampop", "Artists - Female", {
        {pid::tuneScale, 2}, {pid::tuneVoiceType, 1}, {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 74}, {pid::tuneFlexTune, 56}, {pid::tuneVibrato, 86}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 3}, {pid::eqLowCut, 82}, {pid::eqHighCut, 15200}, {pid::eqLowGain, 1.2f}, {pid::eqAir, 24},
        {pid::compCharacter, 1}, {pid::compAmount, 46}, {pid::tapeAmount, 30},
        {pid::reverbType, 8}, {pid::reverbMix, 30}, {pid::reverbTime, 3.0f}, {pid::reverbTone, -20}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 15}, {pid::delayDuck, 60},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 20},
        {pid::inputGain, 1.5f}, {pid::outputGain, 0.7f}
    });
    add("Clairo - Charm Vintage Indie", "Artists - Female", {
        {pid::tuneScale, 1}, {pid::tuneVoiceType, 2}, {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 78}, {pid::tuneFlexTune, 60}, {pid::tuneVibrato, 88}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 5}, {pid::eqLowCut, 86}, {pid::eqHighCut, 13600}, {pid::eqLowGain, 1.4f},
        {pid::compCharacter, 3}, {pid::compAmount, 42}, {pid::tapeAmount, 38},
        {pid::reverbType, 11}, {pid::reverbMix, 16}, {pid::reverbTime, 1.4f}, {pid::reverbTone, -28}, {pid::spaceDuck, 40},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 22},
        {pid::inputGain, 1.4f}, {pid::outputGain, 0.8f}
    });
    add("Omar Apollo - Ivory Silky R&B", "Artists - Male", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 60}, {pid::tuneFlexTune, 44}, {pid::tuneVibrato, 78}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 1}, {pid::eqLowCut, 84}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 26},
        {pid::compCharacter, 1}, {pid::compAmount, 52}, {pid::glueAmount, 36}, {pid::tapeAmount, 24},
        {pid::reverbType, 8}, {pid::reverbMix, 24}, {pid::reverbTime, 2.3f}, {pid::spaceDuck, 45},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.5f}
    });

    // +20 Artist Eras (MJ, XXXTENTACION, Weeknd, Drake, Travis, Billie, Ariana, Taylor, Kanye, Bieber, Post, Frank, Lana)
    add("Michael Jackson - 1979 Off The Wall", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 12}, {pid::tuneHumanize, 80}, {pid::tuneFlexTune, 62}, {pid::tuneVibrato, 92}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 3}, {pid::eqLowCut, 82}, {pid::eqLowGain, 1.4f}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, 1.6f}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 22},
        {pid::compCharacter, 3}, {pid::compAmount, 48}, {pid::glueAmount, 34}, {pid::tapeAmount, 34},
        {pid::reverbType, 8}, {pid::reverbMix, 18}, {pid::reverbTime, 1.7f}, {pid::spaceDuck, 40},
        {pid::inputGain, 1.4f}, {pid::outputGain, 0.6f}
    });
    add("Michael Jackson - 1982 Thriller Era", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 16}, {pid::tuneHumanize, 74}, {pid::tuneFlexTune, 56}, {pid::tuneVibrato, 88}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 2}, {pid::eqLowCut, 96}, {pid::eqMidFreq, 2500}, {pid::eqMidGain, 2.2f}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 28},
        {pid::compCharacter, 5}, {pid::compAmount, 58}, {pid::glueAmount, 38}, {pid::tapeAmount, 24},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::reverbTime, 1.5f}, {pid::spaceDuck, 44},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 12}, {pid::delayDuck, 52},
        {pid::inputGain, 1.4f}, {pid::outputGain, 0.4f}
    });
    add("Michael Jackson - 1987 Bad Era", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 15}, {pid::tuneHumanize, 74}, {pid::tuneFlexTune, 56}, {pid::tuneVibrato, 88}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 7}, {pid::eqLowCut, 106}, {pid::eqMidFreq, 2900}, {pid::eqMidGain, 2.6f}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 32},
        {pid::compCharacter, 5}, {pid::compAmount, 64}, {pid::glueAmount, 40}, {pid::exciterAmount, 26},
        {pid::reverbType, 7}, {pid::reverbMix, 19}, {pid::reverbTime, 1.8f}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 18},
        {pid::inputGain, 1.6f}, {pid::outputGain, -0.4f}
    });
    add("Michael Jackson - 1991 Dangerous Era", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 68}, {pid::tuneFlexTune, 50}, {pid::tuneVibrato, 82}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 6}, {pid::eqLowCut, 102}, {pid::eqHighGain, 2.8f}, {pid::eqAir, 34},
        {pid::compCharacter, 0}, {pid::compAmount, 62}, {pid::glueAmount, 42},
        {pid::reverbType, 5}, {pid::reverbMix, 21}, {pid::reverbTime, 2.0f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 26},
        {pid::inputGain, 1.4f}, {pid::outputGain, 0.2f}
    });
    add("XXXTENTACION - 2016 SoundCloud Raw", "Artist Eras", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 36},
        {pid::eqCharacter, 7}, {pid::eqLowCut, 128}, {pid::eqMidFreq, 2200}, {pid::eqMidGain, 3.0f}, {pid::eqHighGain, 1.8f},
        {pid::compCharacter, 5}, {pid::compAmount, 74}, {pid::tapeAmount, 36},
        {pid::reverbType, 4}, {pid::reverbMix, 8}, {pid::reverbTime, 0.65f},
        {pid::fxOn, 1}, {pid::fx1Type, 6}, {pid::fx1Amount, 34},
        {pid::inputGain, 2.0f}, {pid::outputGain, -1.6f}
    });
    add("XXXTENTACION - 2018 'Skins' Dark", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 48}, {pid::tuneHumanize, 44}, {pid::tuneFlexTune, 30}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 5}, {pid::eqLowCut, 86}, {pid::eqHighCut, 14600}, {pid::eqLowGain, 1.4f},
        {pid::compCharacter, 4}, {pid::compAmount, 60}, {pid::tapeAmount, 30},
        {pid::reverbType, 2}, {pid::reverbMix, 26}, {pid::reverbTime, 2.6f}, {pid::reverbTone, -30}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 22},
        {pid::inputGain, 1.4f}, {pid::outputGain, 0.2f}
    });
    add("The Weeknd - 2015 BBTM Pop", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 48}, {pid::tuneFlexTune, 32}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 6}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 32},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::glueAmount, 38},
        {pid::reverbType, 5}, {pid::reverbMix, 22}, {pid::reverbTime, 2.1f}, {pid::spaceDuck, 48},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14}, {pid::delayDuck, 56},
        {pid::inputGain, 1.1f}, {pid::outputGain, 0.4f}
    });
    add("The Weeknd - 2022 Dawn FM 80s", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 40}, {pid::tuneHumanize, 50}, {pid::tuneFlexTune, 34}, {pid::tuneVibrato, 66}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 6}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 34},
        {pid::compCharacter, 1}, {pid::compAmount, 56}, {pid::glueAmount, 40},
        {pid::reverbType, 7}, {pid::reverbMix, 25}, {pid::reverbTime, 2.4f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 34}, {pid::fx2Type, 1}, {pid::fx2Amount, 24},
        {pid::inputGain, 1.1f}, {pid::outputGain, 0.4f}
    });
    add("The Weeknd - 2025 Hurry Up Tomorrow", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 46}, {pid::tuneHumanize, 46}, {pid::tuneFlexTune, 30}, {pid::tuneVibrato, 62}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 1}, {pid::eqLowCut, 90}, {pid::eqLowGain, 1.2f}, {pid::eqHighGain, 2.4f}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 58}, {pid::glueAmount, 42}, {pid::tapeAmount, 22},
        {pid::reverbType, 13}, {pid::reverbMix, 30}, {pid::reverbTime, 3.1f}, {pid::spaceDuck, 52},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 16}, {pid::delayDuck, 62},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 28},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.3f}
    });
    add("Drake - 2016 Views Late Night", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 44}, {pid::tuneHumanize, 48}, {pid::tuneFlexTune, 34}, {pid::tuneVibrato, 62}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 5}, {pid::eqLowCut, 80}, {pid::eqHighCut, 11800}, {pid::eqLowGain, 1.8f}, {pid::eqHighGain, -1.0f},
        {pid::compCharacter, 3}, {pid::compAmount, 56}, {pid::tapeAmount, 32},
        {pid::reverbType, 2}, {pid::reverbMix, 25}, {pid::reverbTime, 2.5f}, {pid::reverbTone, -36}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 14}, {pid::delayTone, -48}, {pid::delayDuck, 58},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.6f}
    });
    add("Drake - 2018 Scorpion Double", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 38}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 3}, {pid::eqLowCut, 86}, {pid::eqLowGain, 1.2f}, {pid::eqHighGain, 1.4f}, {pid::eqAir, 18},
        {pid::compCharacter, 4}, {pid::compAmount, 62}, {pid::glueAmount, 36}, {pid::tapeAmount, 26},
        {pid::reverbType, 8}, {pid::reverbMix, 16}, {pid::reverbTime, 1.6f}, {pid::spaceDuck, 44},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.4f}
    });
    add("Travis Scott - 2023 Utopia Arena", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 90}, {pid::tuneHumanize, 14}, {pid::tuneFlexTune, 8}, {pid::tuneVibrato, 20}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 1}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.0f}, {pid::eqAir, 28},
        {pid::compCharacter, 4}, {pid::compAmount, 66}, {pid::tapeAmount, 24},
        {pid::reverbType, 13}, {pid::reverbMix, 31}, {pid::reverbTime, 3.3f}, {pid::reverbTone, -24}, {pid::spaceDuck, 52},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 18}, {pid::delayFeedback, 40}, {pid::delayDuck, 66},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22},
        {pid::inputGain, 1.3f}, {pid::outputGain, -0.3f}
    });
    add("Billie Eilish - 2021 Happier Than Ever", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 16}, {pid::tuneHumanize, 76}, {pid::tuneFlexTune, 56}, {pid::tuneVibrato, 86}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 5}, {pid::eqLowCut, 74}, {pid::eqLowGain, 1.8f}, {pid::eqHighGain, 1.6f}, {pid::eqAir, 24},
        {pid::compCharacter, 3}, {pid::compAmount, 52}, {pid::tapeAmount, 28},
        {pid::reverbType, 9}, {pid::reverbMix, 24}, {pid::reverbTime, 2.5f}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 16},
        {pid::inputGain, 1.5f}, {pid::outputGain, 0.6f}
    });
    add("Ariana Grande - 2024 Eternal Sunshine", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneVoiceType, 1}, {pid::tuneRetuneSpeed, 34}, {pid::tuneHumanize, 56}, {pid::tuneFlexTune, 40}, {pid::tuneVibrato, 76}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 44}, {pid::eqCharacter, 6}, {pid::eqLowCut, 102}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 56}, {pid::glueAmount, 40}, {pid::exciterAmount, 22},
        {pid::reverbType, 5}, {pid::reverbMix, 24}, {pid::reverbTime, 2.2f}, {pid::spaceDuck, 48},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 14}, {pid::delayDuck, 56},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 24},
        {pid::inputGain, 1.0f}, {pid::outputGain, 0.4f}
    });
    add("Taylor Swift - 2014 1989 Gloss", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneVoiceType, 2}, {pid::tuneRetuneSpeed, 32}, {pid::tuneHumanize, 56}, {pid::tuneFlexTune, 40}, {pid::tuneVibrato, 74}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 2}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.6f}, {pid::eqAir, 34},
        {pid::compCharacter, 0}, {pid::compAmount, 58}, {pid::glueAmount, 38},
        {pid::reverbType, 7}, {pid::reverbMix, 21}, {pid::reverbTime, 1.9f}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 12}, {pid::delayDuck, 54},
        {pid::inputGain, 1.1f}, {pid::outputGain, 0.4f}
    });
    add("Kanye West - 2010 MBDTF Stadium", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 32}, {pid::tuneFlexTune, 22}, {pid::tuneVibrato, 48}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 7}, {pid::eqLowCut, 94}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 1.8f},
        {pid::compCharacter, 4}, {pid::compAmount, 68}, {pid::glueAmount, 40}, {pid::tapeAmount, 28},
        {pid::reverbType, 13}, {pid::reverbMix, 24}, {pid::reverbTime, 2.6f}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 24},
        {pid::inputGain, 1.6f}, {pid::outputGain, -0.6f}
    });
    add("Justin Bieber - 2013 Journals R&B", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 42}, {pid::tuneHumanize, 48}, {pid::tuneFlexTune, 34}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 1}, {pid::eqLowCut, 86}, {pid::eqHighGain, 2.0f}, {pid::eqAir, 26},
        {pid::compCharacter, 1}, {pid::compAmount, 54}, {pid::glueAmount, 36},
        {pid::reverbType, 8}, {pid::reverbMix, 23}, {pid::reverbTime, 2.2f}, {pid::spaceDuck, 46},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 13}, {pid::delayDuck, 56},
        {pid::inputGain, 1.1f}, {pid::outputGain, 0.4f}
    });
    add("Post Malone - 2019 Hollywood's Bleeding", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 72}, {pid::tuneHumanize, 24}, {pid::tuneFlexTune, 18}, {pid::tuneVibrato, 42}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 2}, {pid::eqLowCut, 94}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 28},
        {pid::compCharacter, 0}, {pid::compAmount, 60}, {pid::glueAmount, 38},
        {pid::reverbType, 13}, {pid::reverbMix, 26}, {pid::reverbTime, 2.6f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 22},
        {pid::inputGain, 1.2f}, {pid::outputGain, 0.3f}
    });
    add("Frank Ocean - 2016 Blonde Studio", "Artist Eras", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 72}, {pid::tuneFlexTune, 54}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 4}, {pid::eqLowCut, 84}, {pid::eqHighCut, 16500}, {pid::eqLowGain, 1.0f}, {pid::eqHighGain, 1.4f},
        {pid::compCharacter, 2}, {pid::compAmount, 44}, {pid::tapeAmount, 24},
        {pid::reverbType, 4}, {pid::reverbMix, 15}, {pid::reverbTime, 1.4f}, {pid::spaceDuck, 40},
        {pid::inputGain, 1.3f}, {pid::outputGain, 0.6f}
    });
    add("Lana Del Rey - 2012 Born To Die", "Artist Eras", {
        {pid::tuneScale, 2}, {pid::tuneVoiceType, 2}, {pid::tuneRetuneSpeed, 14}, {pid::tuneHumanize, 78}, {pid::tuneFlexTune, 60}, {pid::tuneVibrato, 90}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 3}, {pid::eqLowCut, 78}, {pid::eqHighCut, 14600}, {pid::eqLowGain, 1.8f}, {pid::eqAir, 18},
        {pid::compCharacter, 3}, {pid::compAmount, 46}, {pid::tapeAmount, 34},
        {pid::reverbType, 2}, {pid::reverbMix, 34}, {pid::reverbTime, 3.6f}, {pid::reverbTone, -28}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 24},
        {pid::inputGain, 1.3f}, {pid::outputGain, 0.6f}
    });

    // +20 Artist-Style Background Vocals, Harmonies & Spatial Ad-Libs (20)
    add("BGV - The Weeknd Falsetto Cloud", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 46}, {pid::tuneHumanize, 46}, {pid::tuneFlexTune, 32}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 48}, {pid::eqCharacter, 1}, {pid::eqLowCut, 155}, {pid::eqMidFreq, 1800}, {pid::eqMidGain, -3.0f}, {pid::eqHighGain, 1.8f}, {pid::eqAir, 30},
        {pid::compCharacter, 1}, {pid::compAmount, 62}, {pid::glueAmount, 44},
        {pid::reverbType, 7}, {pid::reverbMix, 38}, {pid::reverbTime, 3.4f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 32}, {pid::fx2Type, 1}, {pid::fx2Amount, 45},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.5f}
    });
    add("BGV - Michael Jackson Tight Stack", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 24}, {pid::tuneHumanize, 62}, {pid::tuneFlexTune, 42}, {pid::tuneVibrato, 78}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 44}, {pid::eqCharacter, 2}, {pid::eqLowCut, 145}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, -1.8f}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 26},
        {pid::compCharacter, 5}, {pid::compAmount, 64}, {pid::glueAmount, 44},
        {pid::reverbType, 1}, {pid::reverbMix, 20}, {pid::reverbTime, 1.6f}, {pid::spaceDuck, 42},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 28}, {pid::fx2Type, 1}, {pid::fx2Amount, 36},
        {pid::inputGain, 0.8f}, {pid::outputGain, -3.0f}
    });
    add("BGV - SZA Velvety Doubles", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 58}, {pid::tuneFlexTune, 42}, {pid::tuneVibrato, 74}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 44}, {pid::eqCharacter, 5}, {pid::eqLowCut, 140}, {pid::eqHighCut, 15200}, {pid::eqMidFreq, 1500}, {pid::eqMidGain, -2.5f},
        {pid::compCharacter, 1}, {pid::compAmount, 58}, {pid::tapeAmount, 30},
        {pid::reverbType, 8}, {pid::reverbMix, 32}, {pid::reverbTime, 2.9f}, {pid::reverbTone, -20}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 28}, {pid::fx2Type, 1}, {pid::fx2Amount, 38},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.4f}
    });
    add("BGV - Billie Eilish Wide Whisper", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 18}, {pid::tuneHumanize, 72}, {pid::tuneFlexTune, 52}, {pid::tuneVibrato, 84}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 52}, {pid::eqCharacter, 1}, {pid::eqLowCut, 165}, {pid::eqMidFreq, 1900}, {pid::eqMidGain, -3.5f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 62}, {pid::glueAmount, 46},
        {pid::reverbType, 8}, {pid::reverbMix, 28}, {pid::reverbTime, 2.4f}, {pid::spaceDuck, 44},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 62},
        {pid::inputGain, 0.8f}, {pid::outputGain, -3.6f}
    });
    add("BGV - The Neighbourhood Dream Wall", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 38}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 70}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 3}, {pid::eqLowCut, 150}, {pid::eqHighCut, 13800}, {pid::eqMidFreq, 1400}, {pid::eqMidGain, -3.0f},
        {pid::compCharacter, 3}, {pid::compAmount, 58}, {pid::tapeAmount, 34},
        {pid::reverbType, 10}, {pid::reverbMix, 40}, {pid::reverbTime, 4.0f}, {pid::reverbTone, -30}, {pid::spaceDuck, 50},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 34}, {pid::fx2Type, 1}, {pid::fx2Amount, 44},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.8f}
    });
    add("BGV - Frank Ocean Warm Choir", "Background & Harmonies", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 26}, {pid::tuneHumanize, 64}, {pid::tuneFlexTune, 46}, {pid::tuneVibrato, 80}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 5}, {pid::eqLowCut, 135}, {pid::eqHighCut, 14800}, {pid::eqLowGain, 1.0f}, {pid::eqMidFreq, 1600}, {pid::eqMidGain, -2.2f},
        {pid::compCharacter, 1}, {pid::compAmount, 54}, {pid::tapeAmount, 34},
        {pid::reverbType, 9}, {pid::reverbMix, 34}, {pid::reverbTime, 3.0f}, {pid::reverbTone, -18}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 32},
        {pid::inputGain, 0.5f}, {pid::outputGain, -3.4f}
    });
    add("BGV - Travis Scott Distant Ad-Libs", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 86}, {pid::tuneHumanize, 16}, {pid::tuneFlexTune, 10}, {pid::tuneVibrato, 24}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 44}, {pid::eqCharacter, 4}, {pid::eqLowCut, 190}, {pid::eqHighCut, 11500}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, -2.5f},
        {pid::compCharacter, 4}, {pid::compAmount, 68},
        {pid::reverbType, 13}, {pid::reverbMix, 44}, {pid::reverbTime, 4.2f}, {pid::reverbTone, -34}, {pid::spaceDuck, 56},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 28}, {pid::delayFeedback, 52}, {pid::delayTone, -42}, {pid::delayDuck, 70},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 50},
        {pid::inputGain, 0.8f}, {pid::outputGain, -3.8f}
    });
    add("BGV - Ariana Grande Airy Layers", "Background & Harmonies", {
        {pid::tuneScale, 1}, {pid::tuneVoiceType, 1}, {pid::tuneRetuneSpeed, 36}, {pid::tuneHumanize, 52}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 72}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 48}, {pid::eqCharacter, 6}, {pid::eqLowCut, 165}, {pid::eqMidFreq, 2100}, {pid::eqMidGain, -3.0f}, {pid::eqHighGain, 2.2f}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 60}, {pid::glueAmount, 44},
        {pid::reverbType, 6}, {pid::reverbMix, 34}, {pid::reverbTime, 3.0f}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 48},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.4f}
    });
    add("BGV - JVKE Angelic Octave Swell", "Background & Harmonies", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 44}, {pid::tuneHumanize, 48}, {pid::tuneFlexTune, 32}, {pid::tuneVibrato, 68}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 1.5f}, {pid::tuneBendMix, 35},
        {pid::deesserAmount, 46}, {pid::eqCharacter, 2}, {pid::eqLowCut, 150}, {pid::eqMidFreq, 1800}, {pid::eqMidGain, -2.8f}, {pid::eqAir, 36},
        {pid::compCharacter, 1}, {pid::compAmount, 58}, {pid::glueAmount, 42},
        {pid::reverbType, 6}, {pid::reverbMix, 40}, {pid::reverbTime, 3.6f}, {pid::spaceDuck, 50},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 34},
        {pid::inputGain, 0.5f}, {pid::outputGain, -3.6f}
    });
    add("BGV - Bryant Barnes Midnight Pad", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 40}, {pid::tuneHumanize, 54}, {pid::tuneFlexTune, 36}, {pid::tuneVibrato, 70}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 42}, {pid::eqCharacter, 3}, {pid::eqLowCut, 145}, {pid::eqHighCut, 14200}, {pid::eqMidFreq, 1500}, {pid::eqMidGain, -3.2f},
        {pid::compCharacter, 1}, {pid::compAmount, 56}, {pid::tapeAmount, 32},
        {pid::reverbType, 2}, {pid::reverbMix, 38}, {pid::reverbTime, 3.5f}, {pid::reverbTone, -32}, {pid::spaceDuck, 48},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 30}, {pid::fx2Type, 1}, {pid::fx2Amount, 42},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.6f}
    });
    add("BGV - Gospel Choir Wide Stack", "Background & Harmonies", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 22}, {pid::tuneHumanize, 66}, {pid::tuneFlexTune, 48}, {pid::tuneVibrato, 82}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 3}, {pid::eqLowCut, 130}, {pid::eqMidFreq, 1700}, {pid::eqMidGain, -2.0f}, {pid::eqHighGain, 1.6f}, {pid::eqAir, 24},
        {pid::compCharacter, 3}, {pid::compAmount, 58}, {pid::glueAmount, 48}, {pid::tapeAmount, 28},
        {pid::reverbType, 9}, {pid::reverbMix, 34}, {pid::reverbTime, 2.8f}, {pid::spaceDuck, 44},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 42}, {pid::fx2Type, 1}, {pid::fx2Amount, 44},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.2f}
    });
    add("BGV - Pop Stereo Double Wide", "Background & Harmonies", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 44}, {pid::tuneHumanize, 46}, {pid::tuneFlexTune, 32}, {pid::tuneVibrato, 64}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 44}, {pid::eqCharacter, 4}, {pid::eqLowCut, 150}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, -2.8f}, {pid::eqHighGain, 1.6f},
        {pid::compCharacter, 0}, {pid::compAmount, 62}, {pid::glueAmount, 40},
        {pid::reverbType, 5}, {pid::reverbMix, 24}, {pid::reverbTime, 2.0f}, {pid::spaceDuck, 44},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 58},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.2f}
    });
    add("BGV - Telephone Counter-Melody", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 52}, {pid::tuneHumanize, 38}, {pid::tuneFlexTune, 26}, {pid::tuneVibrato, 56}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 36}, {pid::eqCharacter, 7}, {pid::eqLowCut, 220}, {pid::eqHighCut, 7200},
        {pid::compCharacter, 5}, {pid::compAmount, 66},
        {pid::reverbType, 2}, {pid::reverbMix, 26}, {pid::reverbTime, 2.3f}, {pid::spaceDuck, 48},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 18}, {pid::delayDuck, 62},
        {pid::fxOn, 1}, {pid::fx1Type, 10}, {pid::fx1Amount, 82}, {pid::fx2Type, 1}, {pid::fx2Amount, 36},
        {pid::inputGain, 1.2f}, {pid::outputGain, -2.6f}
    });
    add("BGV - Ultra-Wide Ear Candy", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 48}, {pid::tuneHumanize, 44}, {pid::tuneFlexTune, 30}, {pid::tuneVibrato, 62}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 46}, {pid::eqCharacter, 6}, {pid::eqLowCut, 165}, {pid::eqMidFreq, 2000}, {pid::eqMidGain, -2.8f}, {pid::eqAir, 32},
        {pid::compCharacter, 1}, {pid::compAmount, 58},
        {pid::reverbType, 7}, {pid::reverbMix, 30}, {pid::reverbTime, 2.6f}, {pid::spaceDuck, 46},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 72}, {pid::fx2Type, 2}, {pid::fx2Amount, 24},
        {pid::inputGain, 0.5f}, {pid::outputGain, -3.5f}
    });
    add("BGV - Sub-Octave Dark Shadow", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 62}, {pid::tuneHumanize, 32}, {pid::tuneFlexTune, 22}, {pid::tuneVibrato, 48}, {pid::tuneAmount, 100},
        {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -3.0f}, {pid::tuneBendMix, 65},
        {pid::deesserAmount, 34}, {pid::eqCharacter, 5}, {pid::eqLowCut, 72}, {pid::eqHighCut, 11800},
        {pid::compCharacter, 4}, {pid::compAmount, 62},
        {pid::reverbType, 2}, {pid::reverbMix, 28}, {pid::reverbTime, 2.6f}, {pid::reverbTone, -42}, {pid::spaceDuck, 46},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.6f}
    });
    add("BGV - Hard-Left Whisper (100% L)", "Spatial & Single-Ear", {
        {pid::globalPan, -100}, {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 70}, {pid::tuneFlexTune, 50}, {pid::tuneVibrato, 80}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 50}, {pid::eqCharacter, 1}, {pid::eqLowCut, 160}, {pid::eqAir, 30},
        {pid::compCharacter, 1}, {pid::compAmount, 58},
        {pid::reverbType, 8}, {pid::reverbMix, 20}, {pid::reverbTime, 1.8f}, {pid::spaceDuck, 42},
        {pid::inputGain, 1.0f}, {pid::outputGain, -3.0f}
    });
    add("BGV - Hard-Right Whisper (100% R)", "Spatial & Single-Ear", {
        {pid::globalPan, 100}, {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 20}, {pid::tuneHumanize, 70}, {pid::tuneFlexTune, 50}, {pid::tuneVibrato, 80}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 50}, {pid::eqCharacter, 1}, {pid::eqLowCut, 160}, {pid::eqAir, 30},
        {pid::compCharacter, 1}, {pid::compAmount, 58},
        {pid::reverbType, 8}, {pid::reverbMix, 20}, {pid::reverbTime, 1.8f}, {pid::spaceDuck, 42},
        {pid::inputGain, 1.0f}, {pid::outputGain, -3.0f}
    });
    add("BGV - Rap Hype Double", "Background & Harmonies", {
        {pid::tuneOn, 0}, {pid::deesserAmount, 42}, {pid::gateThreshold, -50}, {pid::gateAmount, 55},
        {pid::eqCharacter, 4}, {pid::eqLowCut, 175}, {pid::eqMidFreq, 2400}, {pid::eqMidGain, 1.8f},
        {pid::compCharacter, 5}, {pid::compAmount, 68},
        {pid::reverbType, 4}, {pid::reverbMix, 14}, {pid::reverbTime, 1.1f},
        {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 48},
        {pid::inputGain, 0.8f}, {pid::outputGain, -3.0f}
    });
    add("BGV - Indie Shoegaze Wash", "Background & Harmonies", {
        {pid::tuneScale, 2}, {pid::tuneRetuneSpeed, 26}, {pid::tuneHumanize, 64}, {pid::tuneFlexTune, 46}, {pid::tuneVibrato, 80}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 40}, {pid::eqCharacter, 5}, {pid::eqLowCut, 155}, {pid::eqHighCut, 13400}, {pid::eqMidFreq, 1400}, {pid::eqMidGain, -2.5f},
        {pid::compCharacter, 2}, {pid::compAmount, 52}, {pid::tapeAmount, 36},
        {pid::reverbType, 10}, {pid::reverbMix, 48}, {pid::reverbTime, 5.0f}, {pid::reverbTone, -28}, {pid::spaceDuck, 52},
        {pid::fxOn, 1}, {pid::fx1Type, 4}, {pid::fx1Amount, 28}, {pid::fx2Type, 1}, {pid::fx2Amount, 50},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.8f}
    });
    add("BGV - Warm Analog Oohs", "Background & Harmonies", {
        {pid::tuneScale, 1}, {pid::tuneRetuneSpeed, 30}, {pid::tuneHumanize, 60}, {pid::tuneFlexTune, 44}, {pid::tuneVibrato, 78}, {pid::tuneAmount, 100},
        {pid::deesserAmount, 38}, {pid::eqCharacter, 5}, {pid::eqLowCut, 130}, {pid::eqHighCut, 14200}, {pid::eqLowGain, 1.0f}, {pid::eqMidFreq, 1500}, {pid::eqMidGain, -2.2f},
        {pid::compCharacter, 3}, {pid::compAmount, 54}, {pid::tapeAmount, 36},
        {pid::reverbType, 8}, {pid::reverbMix, 32}, {pid::reverbTime, 2.8f}, {pid::reverbTone, -24}, {pid::spaceDuck, 44},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 36},
        {pid::inputGain, 0.6f}, {pid::outputGain, -3.4f}
    });
}

} // namespace voxcraft::presets
