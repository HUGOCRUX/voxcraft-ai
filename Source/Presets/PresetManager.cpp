#include "PresetManager.h"

namespace voxcraft::presets
{

namespace pid = voxcraft::params::ids;

PresetManager::PresetManager()
{
    buildFactoryPresets();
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

bool PresetManager::saveUserPreset(const juce::String& name, const juce::AudioProcessorValueTreeState& apvts)
{
    const auto safeName = juce::File::createLegalFileName(name.trim());
    if (safeName.isEmpty())
        return false;

    auto* root = new juce::DynamicObject();
    root->setProperty("name", name.trim());
    root->setProperty("category", "My Presets");
    root->setProperty("version", 1);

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
    factoryPresets.reserve(112);

    auto add = [&](const char* name, const char* cat,
                   std::initializer_list<std::pair<const char*, float>> ov)
    {
        factoryPresets.push_back(makePreset(name, cat, ov));
    };

    // ==================== 1. ARTIST VIBES (24) ====================
    add("Don Toliver — Psyche Auto", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 88}, {pid::tuneScale, 2}, {pid::eqCharacter, 1}, {pid::eqLowCut, 96},
        {pid::eqHighGain, 2.4f}, {pid::eqAir, 32}, {pid::compCharacter, 5}, {pid::compAmount, 58},
        {pid::glueAmount, 36}, {pid::tapeAmount, 26}, {pid::reverbType, 2}, {pid::reverbMix, 30},
        {pid::reverbTime, 2.9f}, {pid::reverbTone, -20}, {pid::delayOn, 1}, {pid::delaySyncDiv, 7},
        {pid::delayMix, 18}, {pid::delayFeedback, 34}, {pid::spaceDuck, 58}, {pid::fxOn, 1},
        {pid::fx1Type, 2}, {pid::fx1Amount, 22}, {pid::fx2Type, 1}, {pid::fx2Amount, 28}, {pid::fx2PostSpace, 1}
    });
    add("Travis Scott — Astroworld", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 94}, {pid::tuneScale, 2}, {pid::eqCharacter, 1}, {pid::eqLowCut, 100},
        {pid::eqMidFreq, 2800}, {pid::eqMidGain, 1.8f}, {pid::eqHighGain, 2.5f}, {pid::compCharacter, 5},
        {pid::compAmount, 64}, {pid::glueAmount, 38}, {pid::tapeAmount, 30}, {pid::exciterAmount, 28},
        {pid::reverbType, 10}, {pid::reverbMix, 34}, {pid::reverbTime, 3.4f}, {pid::reverbTone, -18},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 20}, {pid::delayFeedback, 38},
        {pid::spaceDuck, 64}, {pid::fxOn, 1}, {pid::fx1Type, 3}, {pid::fx1Amount, 18}, {pid::fx2Type, 1}, {pid::fx2Amount, 30}
    });
    add("Drake — Midnight OVO", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 62}, {pid::tuneScale, 2}, {pid::eqCharacter, 5}, {pid::eqLowCut, 80},
        {pid::eqHighCut, 14200}, {pid::eqLowGain, 1.8f}, {pid::eqMidFreq, 340}, {pid::eqMidGain, -2.0f},
        {pid::eqAir, 12}, {pid::compCharacter, 3}, {pid::compAmount, 50}, {pid::glueAmount, 36},
        {pid::tapeAmount, 36}, {pid::reverbType, 2}, {pid::reverbMix, 22}, {pid::reverbTime, 2.1f},
        {pid::reverbTone, -42}, {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 14},
        {pid::delayTone, -48}, {pid::spaceDuck, 52}, {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 24}
    });
    add("The Weeknd — Starboy Gloss", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 46}, {pid::eqCharacter, 6}, {pid::eqLowCut, 92}, {pid::eqHighGain, 3.2f},
        {pid::eqAir, 52}, {pid::compCharacter, 1}, {pid::compAmount, 48}, {pid::glueAmount, 38},
        {pid::exciterAmount, 30}, {pid::reverbType, 7}, {pid::reverbMix, 22}, {pid::reverbTime, 1.9f},
        {pid::reverbTone, 24}, {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 13},
        {pid::spaceDuck, 48}, {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 24}
    });
    add("Playboi Carti — Rage Lead", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 97}, {pid::tuneScale, 2}, {pid::eqCharacter, 2}, {pid::eqLowCut, 112},
        {pid::eqMidFreq, 2400}, {pid::eqMidGain, 2.5f}, {pid::eqHighGain, 3.4f}, {pid::compCharacter, 4},
        {pid::compAmount, 68}, {pid::glueAmount, 42}, {pid::exciterAmount, 35}, {pid::reverbType, 5},
        {pid::reverbMix, 19}, {pid::reverbTime, 1.7f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 3},
        {pid::delayMix, 15}, {pid::spaceDuck, 62}, {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 28},
        {pid::fx2Type, 1}, {pid::fx2Amount, 36}
    });
    add("Yeat — Twizzy Rich", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 96}, {pid::tuneScale, 2}, {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -2},
        {pid::tuneBendMix, 16}, {pid::eqCharacter, 2}, {pid::eqLowCut, 104}, {pid::eqHighGain, 3.0f},
        {pid::compCharacter, 4}, {pid::compAmount, 65}, {pid::tapeAmount, 22}, {pid::reverbType, 2},
        {pid::reverbMix, 24}, {pid::reverbTime, 2.2f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 7},
        {pid::delayMix, 16}, {pid::spaceDuck, 60}, {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 22},
        {pid::fx2Type, 1}, {pid::fx2Amount, 32}
    });
    add("Juice WRLD — Lucid Melodic", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 85}, {pid::tuneScale, 2}, {pid::eqCharacter, 1}, {pid::eqLowCut, 96},
        {pid::eqHighGain, 2.8f}, {pid::eqAir, 42}, {pid::compCharacter, 0}, {pid::compAmount, 54},
        {pid::glueAmount, 32}, {pid::exciterAmount, 28}, {pid::reverbType, 9}, {pid::reverbMix, 26},
        {pid::reverbTime, 2.5f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 17},
        {pid::spaceDuck, 55}, {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 28}
    });
    add("Lil Uzi Vert — Eternal Pop-Trap", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 88}, {pid::eqCharacter, 6}, {pid::eqLowCut, 102}, {pid::eqHighGain, 3.2f},
        {pid::eqAir, 45}, {pid::compCharacter, 5}, {pid::compAmount, 56}, {pid::reverbType, 6},
        {pid::reverbMix, 23}, {pid::reverbTime, 2.0f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 6},
        {pid::delayMix, 16}, {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 20}
    });
    add("Justin Bieber — Clean Pop Vox", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 40}, {pid::eqCharacter, 6}, {pid::eqLowCut, 88}, {pid::eqHighGain, 2.6f},
        {pid::eqAir, 48}, {pid::compCharacter, 1}, {pid::compAmount, 46}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 17}, {pid::reverbTime, 1.4f}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 6}, {pid::delayMix, 11}, {pid::spaceDuck, 45}
    });
    add("SZA — SOS Velvet R&B", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 36}, {pid::eqCharacter, 5}, {pid::eqLowCut, 78}, {pid::eqLowGain, 1.6f},
        {pid::eqHighGain, 1.8f}, {pid::eqAir, 32}, {pid::compCharacter, 1}, {pid::compAmount, 44},
        {pid::glueAmount, 38}, {pid::tapeAmount, 34}, {pid::reverbType, 5}, {pid::reverbMix, 25},
        {pid::reverbTime, 2.1f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12},
        {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 24}
    });
    add("Billie Eilish — Whisper Close", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 14}, {pid::gateThreshold, -62}, {pid::gateAmount, 20}, {pid::eqCharacter, 3},
        {pid::eqLowCut, 68}, {pid::eqLowGain, 2.5f}, {pid::eqAir, 34}, {pid::compCharacter, 2},
        {pid::compAmount, 38}, {pid::glueAmount, 32}, {pid::tapeAmount, 28}, {pid::reverbType, 12},
        {pid::reverbMix, 12}, {pid::reverbTime, 0.9f}, {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 18}
    });
    add("Bad Bunny — Verano Urbano", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 76}, {pid::eqCharacter, 1}, {pid::eqLowCut, 92}, {pid::eqHighGain, 2.4f},
        {pid::eqAir, 35}, {pid::compCharacter, 0}, {pid::compAmount, 52}, {pid::glueAmount, 34},
        {pid::tapeAmount, 22}, {pid::reverbType, 1}, {pid::reverbMix, 19}, {pid::reverbTime, 1.45f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 15}, {pid::spaceDuck, 52}
    });
    add("Frank Ocean — Blonde Tape", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 42}, {pid::eqCharacter, 5}, {pid::eqLowCut, 76}, {pid::eqLowGain, 2.0f},
        {pid::eqHighCut, 15800}, {pid::compCharacter, 3}, {pid::compAmount, 40}, {pid::tapeAmount, 42},
        {pid::reverbType, 8}, {pid::reverbMix, 22}, {pid::reverbTime, 1.9f}, {pid::fxOn, 1},
        {pid::fx1Type, 3}, {pid::fx1Amount, 12}
    });
    add("Post Malone — Wide Vibrato", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 78}, {pid::eqCharacter, 1}, {pid::eqLowCut, 90}, {pid::eqHighGain, 2.4f},
        {pid::eqAir, 36}, {pid::compCharacter, 0}, {pid::compAmount, 54}, {pid::reverbType, 7},
        {pid::reverbMix, 25}, {pid::reverbTime, 2.4f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 3},
        {pid::delayMix, 15}, {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 26},
        {pid::fx2Type, 1}, {pid::fx2Amount, 30}
    });
    add("Kendrick Lamar — Crisp Storytelling", "Artist Vibes", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 2}, {pid::eqLowCut, 98}, {pid::eqMidFreq, 2500},
        {pid::eqMidGain, 2.2f}, {pid::eqHighGain, 1.8f}, {pid::compCharacter, 5}, {pid::compAmount, 58},
        {pid::glueAmount, 36}, {pid::tapeAmount, 26}, {pid::reverbType, 4}, {pid::reverbMix, 10},
        {pid::reverbTime, 0.85f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 10}
    });
    add("The Kid LAROI — Bright Emo-Pop", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 80}, {pid::eqCharacter, 6}, {pid::eqLowCut, 96}, {pid::eqHighGain, 3.0f},
        {pid::eqAir, 48}, {pid::compCharacter, 0}, {pid::compAmount, 56}, {pid::exciterAmount, 32},
        {pid::reverbType, 9}, {pid::reverbMix, 24}, {pid::reverbTime, 2.2f}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 6}, {pid::delayMix, 15}
    });
    add("Cigarettes After Sex — Dreamy Haze", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 15}, {pid::eqCharacter, 3}, {pid::eqLowCut, 82}, {pid::eqHighCut, 13800},
        {pid::compCharacter, 2}, {pid::compAmount, 36}, {pid::tapeAmount, 34}, {pid::reverbType, 10},
        {pid::reverbMix, 38}, {pid::reverbTime, 4.0f}, {pid::reverbTone, -24}, {pid::fxOn, 1},
        {pid::fx1Type, 5}, {pid::fx1Amount, 26}, {pid::fx1PostSpace, 1}
    });
    add("Nav — Robotic Smooth", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 95}, {pid::eqCharacter, 4}, {pid::eqLowCut, 95}, {pid::eqHighGain, 2.0f},
        {pid::compCharacter, 4}, {pid::compAmount, 58}, {pid::reverbType, 3}, {pid::reverbMix, 22},
        {pid::reverbTime, 1.9f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 16}
    });
    add("Lil Baby — Atlanta Pocket", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 84}, {pid::eqCharacter, 2}, {pid::eqLowCut, 104}, {pid::eqHighGain, 2.4f},
        {pid::compCharacter, 5}, {pid::compAmount, 62}, {pid::glueAmount, 38}, {pid::reverbType, 1},
        {pid::reverbMix, 15}, {pid::reverbTime, 1.3f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 12}
    });
    add("Bryson Tiller — Trapsoul", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 60}, {pid::eqCharacter, 5}, {pid::eqLowCut, 85}, {pid::eqHighCut, 14000},
        {pid::compCharacter, 3}, {pid::compAmount, 48}, {pid::tapeAmount, 30}, {pid::reverbType, 2},
        {pid::reverbMix, 24}, {pid::reverbTime, 2.3f}, {pid::reverbTone, -35}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 3}, {pid::delayMix, 14}, {pid::delayTone, -40}
    });
    add("Future — Monster Low", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 92}, {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -1.5f}, {pid::tuneBendMix, 20},
        {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::compCharacter, 4}, {pid::compAmount, 60},
        {pid::reverbType, 2}, {pid::reverbMix, 22}, {pid::reverbTime, 2.1f}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 7}, {pid::delayMix, 15}
    });
    add("Ariana Grande — Whistle Air", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 32}, {pid::eqCharacter, 6}, {pid::eqLowCut, 105}, {pid::eqHighGain, 3.4f},
        {pid::eqAir, 62}, {pid::compCharacter, 1}, {pid::compAmount, 46}, {pid::glueAmount, 38},
        {pid::reverbType, 7}, {pid::reverbMix, 24}, {pid::reverbTime, 2.1f}, {pid::fxOn, 1},
        {pid::fx1Type, 1}, {pid::fx1Amount, 28}
    });
    add("Harry Styles — Vintage Pop-Rock", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 18}, {pid::eqCharacter, 3}, {pid::eqLowCut, 85}, {pid::eqLowGain, 1.5f},
        {pid::compCharacter, 3}, {pid::compAmount, 44}, {pid::tapeAmount, 36}, {pid::reverbType, 11},
        {pid::reverbMix, 18}, {pid::reverbTime, 1.5f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 14}
    });
    add("Rosalia — Avant Flamenco Pop", "Artist Vibes", {
        {pid::tuneRetuneSpeed, 52}, {pid::eqCharacter, 2}, {pid::eqLowCut, 95}, {pid::eqHighGain, 2.8f},
        {pid::eqAir, 40}, {pid::compCharacter, 5}, {pid::compAmount, 54}, {pid::reverbType, 8},
        {pid::reverbMix, 20}, {pid::reverbTime, 1.7f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 13}
    });

    // ==================== 2. HIP-HOP & TRAP (20) ====================
    add("New Rap Lead", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 78}, {pid::eqCharacter, 1}, {pid::eqLowCut, 98}, {pid::eqHighGain, 2.6f},
        {pid::eqAir, 32}, {pid::compCharacter, 5}, {pid::compAmount, 58}, {pid::glueAmount, 34},
        {pid::reverbType, 1}, {pid::reverbMix, 16}, {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 12}
    });
    add("Smooth Bars", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 22}, {pid::eqCharacter, 5}, {pid::eqLowCut, 88}, {pid::eqHighGain, 1.4f},
        {pid::compCharacter, 3}, {pid::compAmount, 48}, {pid::tapeAmount, 32}, {pid::reverbType, 4},
        {pid::reverbMix, 11}, {pid::reverbTime, 0.9f}
    });
    add("Dark Trap Lead", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 90}, {pid::tuneScale, 2}, {pid::eqCharacter, 0}, {pid::eqLowCut, 96},
        {pid::eqHighCut, 15200}, {pid::compCharacter, 4}, {pid::compAmount, 60}, {pid::reverbType, 2},
        {pid::reverbMix, 26}, {pid::reverbTime, 2.5f}, {pid::reverbTone, -28}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 7}, {pid::delayMix, 16}, {pid::spaceDuck, 56}
    });
    add("Melodic Trap", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 85}, {pid::eqCharacter, 1}, {pid::eqLowCut, 94}, {pid::eqAir, 38},
        {pid::compCharacter, 0}, {pid::compAmount, 52}, {pid::reverbType, 9}, {pid::reverbMix, 24},
        {pid::reverbTime, 2.2f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 15}
    });
    add("Rage Adlibs", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 98}, {pid::eqLowCut, 220}, {pid::eqHighCut, 11000}, {pid::compCharacter, 5},
        {pid::compAmount, 72}, {pid::reverbType, 13}, {pid::reverbMix, 36}, {pid::reverbTime, 3.0f},
        {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 26}, {pid::delayFeedback, 45},
        {pid::fxOn, 1}, {pid::fx1Type, 6}, {pid::fx1Amount, 28}, {pid::fx2Type, 1}, {pid::fx2Amount, 65}
    });
    add("Hard Drill Lead", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 42}, {pid::eqCharacter, 2}, {pid::eqLowCut, 108}, {pid::eqMidFreq, 2700},
        {pid::eqMidGain, 2.6f}, {pid::compCharacter, 5}, {pid::compAmount, 66}, {pid::exciterAmount, 28},
        {pid::reverbType, 12}, {pid::reverbMix, 10}, {pid::delayOn, 1}, {pid::delaySyncDiv, 11}, {pid::delayMix, 12}
    });
    add("Boom Bap Classic", "Hip-Hop & Trap", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 3}, {pid::eqLowCut, 85}, {pid::eqMidFreq, 1800},
        {pid::eqMidGain, 1.5f}, {pid::compCharacter, 0}, {pid::compAmount, 54}, {pid::tapeAmount, 45},
        {pid::reverbType, 11}, {pid::reverbMix, 9}, {pid::reverbTime, 0.8f}
    });
    add("Lo-Fi Rap Verse", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 25}, {pid::eqLowCut, 140}, {pid::eqHighCut, 8500}, {pid::compCharacter, 3},
        {pid::compAmount, 46}, {pid::tapeAmount, 55}, {pid::reverbType, 4}, {pid::reverbMix, 15},
        {pid::fxOn, 1}, {pid::fx1Type, 9}, {pid::fx1Amount, 42}
    });
    add("Atlanta Gloss", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 86}, {pid::eqCharacter, 6}, {pid::eqLowCut, 100}, {pid::eqHighGain, 3.0f},
        {pid::eqAir, 45}, {pid::compCharacter, 5}, {pid::compAmount, 60}, {pid::reverbType, 1},
        {pid::reverbMix, 18}, {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 14}
    });
    add("Wide Hook Lead", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 80}, {pid::eqCharacter, 1}, {pid::eqAir, 40}, {pid::compCharacter, 4},
        {pid::compAmount, 56}, {pid::reverbType, 0}, {pid::reverbMix, 24}, {pid::fxOn, 1},
        {pid::fx1Type, 1}, {pid::fx1Amount, 45}, {pid::fx2Type, 2}, {pid::fx2Amount, 18}
    });
    add("Aggressive Double", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 70}, {pid::tuneBendOctave, 0}, {pid::tuneBendMix, 18}, {pid::compCharacter, 5},
        {pid::compAmount, 68}, {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 30}
    });
    add("Underwater Hook", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 88}, {pid::eqHighCut, 6500}, {pid::eqHighGain, -4.0f}, {pid::compCharacter, 2},
        {pid::compAmount, 48}, {pid::reverbType, 2}, {pid::reverbMix, 38}, {pid::reverbTime, 3.2f},
        {pid::reverbTone, -65}, {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 30}
    });
    add("Crisp Bars", "Hip-Hop & Trap", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 2}, {pid::eqLowCut, 96}, {pid::eqHighGain, 2.4f},
        {pid::eqAir, 26}, {pid::compCharacter, 0}, {pid::compAmount, 56}, {pid::reverbType, 12}, {pid::reverbMix, 8}
    });
    add("Heavy 808 Cut", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 75}, {pid::eqLowCut, 130}, {pid::eqLowGain, -2.5f}, {pid::eqMidFreq, 2800},
        {pid::eqMidGain, 2.5f}, {pid::compCharacter, 5}, {pid::compAmount, 62}, {pid::exciterAmount, 30}
    });
    add("Triplet Bounce", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 82}, {pid::compCharacter, 0}, {pid::compAmount, 55}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 8}, {pid::delayMix, 18}, {pid::delayFeedback, 30}, {pid::spaceDuck, 62}
    });
    add("Cloud Rap", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 84}, {pid::eqCharacter, 3}, {pid::reverbType, 10}, {pid::reverbMix, 34},
        {pid::reverbTime, 3.6f}, {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 28}
    });
    add("Midnight Auto", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 95}, {pid::tuneScale, 2}, {pid::eqCharacter, 5}, {pid::reverbType, 2},
        {pid::reverbMix, 25}, {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 16}
    });
    add("Raw Street Vox", "Hip-Hop & Trap", {
        {pid::tuneOn, 0}, {pid::gateAmount, 45}, {pid::eqCharacter, 7}, {pid::compCharacter, 5},
        {pid::compAmount, 64}, {pid::tapeAmount, 32}, {pid::reverbType, 4}, {pid::reverbMix, 8}
    });
    add("Phonk Drive", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 40}, {pid::eqLowCut, 160}, {pid::eqHighCut, 9200}, {pid::compCharacter, 4},
        {pid::compAmount, 70}, {pid::fxOn, 1}, {pid::fx1Type, 6}, {pid::fx1Amount, 45},
        {pid::fx2Type, 9}, {pid::fx2Amount, 35}
    });
    add("Choir Stack Lead", "Hip-Hop & Trap", {
        {pid::tuneRetuneSpeed, 82}, {pid::tuneBendOctave, 2}, {pid::tuneBendMix, 14}, {pid::reverbType, 13},
        {pid::reverbMix, 30}, {pid::reverbTime, 3.1f}, {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 32}
    });

    // ==================== 3. R&B & POP (20) ====================
    add("Warm R&B Silk", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 38}, {pid::eqCharacter, 5}, {pid::eqLowCut, 78}, {pid::eqLowGain, 1.5f},
        {pid::eqAir, 32}, {pid::compCharacter, 1}, {pid::compAmount, 44}, {pid::glueAmount, 36},
        {pid::tapeAmount, 28}, {pid::reverbType, 5}, {pid::reverbMix, 22}, {pid::reverbTime, 1.9f}
    });
    add("Airy Modern Pop", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 48}, {pid::eqCharacter, 6}, {pid::eqLowCut, 94}, {pid::eqHighGain, 3.0f},
        {pid::eqAir, 55}, {pid::compCharacter, 1}, {pid::compAmount, 50}, {pid::glueAmount, 36},
        {pid::exciterAmount, 28}, {pid::reverbType, 7}, {pid::reverbMix, 20}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 6}, {pid::delayMix, 12}
    });
    add("Uptown Gloss", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 42}, {pid::eqCharacter, 6}, {pid::eqAir, 50}, {pid::compCharacter, 0},
        {pid::compAmount, 52}, {pid::reverbType, 1}, {pid::reverbMix, 17}, {pid::fxOn, 1},
        {pid::fx1Type, 1}, {pid::fx1Amount, 24}
    });
    add("Crisp R&B", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 44}, {pid::eqCharacter, 2}, {pid::eqLowCut, 88}, {pid::eqHighGain, 2.5f},
        {pid::eqAir, 38}, {pid::compCharacter, 1}, {pid::compAmount, 48}, {pid::reverbType, 5},
        {pid::reverbMix, 20}, {pid::delayOn, 1}, {pid::delaySyncDiv, 3}, {pid::delayMix, 12}
    });
    add("Velvet Soul", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 20}, {pid::eqCharacter, 3}, {pid::eqLowGain, 2.2f}, {pid::compCharacter, 3},
        {pid::compAmount, 42}, {pid::tapeAmount, 38}, {pid::reverbType, 8}, {pid::reverbMix, 21}
    });
    add("Bedroom Pop", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 28}, {pid::eqCharacter, 3}, {pid::compCharacter, 2}, {pid::compAmount, 36},
        {pid::tapeAmount, 32}, {pid::reverbType, 4}, {pid::reverbMix, 18}, {pid::fxOn, 1},
        {pid::fx1Type, 2}, {pid::fx1Amount, 22}
    });
    add("Radio Ready Lead", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 52}, {pid::eqCharacter, 1}, {pid::eqAir, 46}, {pid::compCharacter, 4},
        {pid::compAmount, 56}, {pid::glueAmount, 40}, {pid::exciterAmount, 28}, {pid::reverbType, 1}, {pid::reverbMix, 16}
    });
    add("Falsetto Float", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 35}, {pid::eqLowCut, 110}, {pid::eqAir, 45}, {pid::compCharacter, 1},
        {pid::compAmount, 42}, {pid::reverbType, 6}, {pid::reverbMix, 30}, {pid::reverbTime, 2.7f}
    });
    add("Silky Mids", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 30}, {pid::eqCharacter, 5}, {pid::eqMidFreq, 800}, {pid::eqMidGain, 1.5f},
        {pid::compCharacter, 1}, {pid::compAmount, 44}, {pid::tapeAmount, 26}, {pid::reverbType, 5}, {pid::reverbMix, 18}
    });
    add("Bright Pop Sparkle", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 50}, {pid::eqCharacter, 2}, {pid::eqHighGain, 3.2f}, {pid::eqAir, 58},
        {pid::reverbType, 6}, {pid::reverbMix, 22}, {pid::exciterAmount, 32}
    });
    add("Late Night R&B", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 58}, {pid::eqHighCut, 14800}, {pid::compCharacter, 3}, {pid::tapeAmount, 34},
        {pid::reverbType, 2}, {pid::reverbMix, 26}, {pid::reverbTone, -30}, {pid::delayOn, 1}, {pid::delayMix, 14}
    });
    add("Acoustic Pop", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 22}, {pid::eqCharacter, 0}, {pid::compCharacter, 2}, {pid::compAmount, 38},
        {pid::reverbType, 4}, {pid::reverbMix, 15}, {pid::reverbTime, 1.2f}
    });
    add("Gospel Choir Lead", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 24}, {pid::eqCharacter, 5}, {pid::compCharacter, 3}, {pid::compAmount, 48},
        {pid::reverbType, 7}, {pid::reverbMix, 28}, {pid::reverbTime, 2.5f}
    });
    add("Synthwave Pop", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 45}, {pid::eqCharacter, 6}, {pid::reverbType, 3}, {pid::reverbMix, 28},
        {pid::reverbTime, 2.4f}, {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 18},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 28}
    });
    add("Dance Top-Line", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 62}, {pid::eqLowCut, 110}, {pid::eqAir, 52}, {pid::compCharacter, 4},
        {pid::compAmount, 62}, {pid::reverbType, 7}, {pid::reverbMix, 22}, {pid::spaceDuck, 68}
    });
    add("Indie Pop Air", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 20}, {pid::eqAir, 42}, {pid::tapeAmount, 28}, {pid::reverbType, 8},
        {pid::reverbMix, 22}, {pid::fxOn, 1}, {pid::fx1Type, 1}, {pid::fx1Amount, 22}
    });
    add("Lush Harmony", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 68}, {pid::eqLowCut, 130}, {pid::reverbType, 9}, {pid::reverbMix, 30},
        {pid::fxOn, 1}, {pid::fx1Type, 5}, {pid::fx1Amount, 36}, {pid::fx2Type, 1}, {pid::fx2Amount, 42}
    });
    add("Sugar Hook", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 56}, {pid::eqCharacter, 6}, {pid::eqAir, 50}, {pid::compCharacter, 0},
        {pid::compAmount, 52}, {pid::delayOn, 1}, {pid::delaySyncDiv, 6}, {pid::delayMix, 15}
    });
    add("Neo-Soul Tape", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 18}, {pid::eqCharacter, 5}, {pid::compCharacter, 3}, {pid::tapeAmount, 45},
        {pid::reverbType, 11}, {pid::reverbMix, 18}, {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 28}
    });
    add("Hyperpop Shine", "R&B & Pop", {
        {pid::tuneRetuneSpeed, 100}, {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 4}, {pid::tuneBendMix, 24},
        {pid::eqAir, 60}, {pid::compCharacter, 5}, {pid::compAmount, 68}, {pid::fxOn, 1},
        {pid::fx1Type, 2}, {pid::fx1Amount, 30}
    });

    // ==================== 4. ROCK & ACOUSTIC (16) ====================
    add("Retro Rock", "Rock & Acoustic", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 3}, {pid::eqLowCut, 95}, {pid::eqMidFreq, 2000},
        {pid::eqMidGain, 2.2f}, {pid::compCharacter, 5}, {pid::compAmount, 58}, {pid::tapeAmount, 44},
        {pid::reverbType, 11}, {pid::reverbMix, 14}, {pid::delayOn, 1}, {pid::delaySyncDiv, 11},
        {pid::delayMix, 18}, {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 24}
    });
    add("Modern Alt Rock", "Rock & Acoustic", {
        {pid::tuneRetuneSpeed, 22}, {pid::eqCharacter, 7}, {pid::eqLowCut, 102}, {pid::compCharacter, 5},
        {pid::compAmount, 60}, {pid::exciterAmount, 26}, {pid::reverbType, 0}, {pid::reverbMix, 18},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 20}
    });
    add("Indie Tape", "Rock & Acoustic", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 3}, {pid::tapeAmount, 48}, {pid::compCharacter, 3},
        {pid::compAmount, 44}, {pid::reverbType, 8}, {pid::reverbMix, 20}, {pid::fxOn, 1},
        {pid::fx1Type, 3}, {pid::fx1Amount, 14}
    });
    add("Gritty Tube Drive", "Rock & Acoustic", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 5}, {pid::compCharacter, 5}, {pid::compAmount, 64},
        {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 48}, {pid::reverbType, 4}, {pid::reverbMix, 14}
    });
    add("Acoustic Intimate", "Rock & Acoustic", {
        {pid::tuneRetuneSpeed, 12}, {pid::eqCharacter, 0}, {pid::eqLowCut, 72}, {pid::eqLowGain, 1.5f},
        {pid::compCharacter, 2}, {pid::compAmount, 32}, {pid::glueAmount, 22}, {pid::reverbType, 12}, {pid::reverbMix, 12}
    });
    add("Singer-Songwriter", "Rock & Acoustic", {
        {pid::tuneRetuneSpeed, 15}, {pid::eqCharacter, 3}, {pid::compCharacter, 2}, {pid::compAmount, 36},
        {pid::tapeAmount, 22}, {pid::reverbType, 4}, {pid::reverbMix, 16}, {pid::reverbTime, 1.3f}
    });
    add("Folk Warmth", "Rock & Acoustic", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 5}, {pid::eqLowGain, 2.0f}, {pid::tapeAmount, 32},
        {pid::compCharacter, 2}, {pid::compAmount, 34}, {pid::reverbType, 8}, {pid::reverbMix, 15}
    });
    add("Arena Rock Lead", "Rock & Acoustic", {
        {pid::tuneRetuneSpeed, 18}, {pid::eqCharacter, 7}, {pid::compCharacter, 5}, {pid::compAmount, 62},
        {pid::reverbType, 13}, {pid::reverbMix, 26}, {pid::reverbTime, 2.8f}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 3}, {pid::delayMix, 16}
    });
    add("Punk Bite", "Rock & Acoustic", {
        {pid::tuneOn, 0}, {pid::eqLowCut, 125}, {pid::eqMidFreq, 2800}, {pid::eqMidGain, 3.0f},
        {pid::compCharacter, 5}, {pid::compAmount, 70}, {pid::fxOn, 1}, {pid::fx1Type, 6}, {pid::fx1Amount, 28}
    });
    add("Grunge Doubler", "Rock & Acoustic", {
        {pid::tuneOn, 0}, {pid::compCharacter, 4}, {pid::compAmount, 60}, {pid::tapeAmount, 40},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 34}, {pid::fx2Type, 8}, {pid::fx2Amount, 24}
    });
    add("Coffeehouse Live", "Rock & Acoustic", {
        {pid::tuneRetuneSpeed, 10}, {pid::gateAmount, 42}, {pid::compCharacter, 2}, {pid::compAmount, 34},
        {pid::reverbType, 12}, {pid::reverbMix, 14}
    });
    add("Ballad Classic", "Rock & Acoustic", {
        {pid::tuneRetuneSpeed, 25}, {pid::eqCharacter, 3}, {pid::compCharacter, 1}, {pid::compAmount, 44},
        {pid::glueAmount, 34}, {pid::reverbType, 7}, {pid::reverbMix, 28}, {pid::reverbTime, 2.6f}
    });
    add("Country Clear", "Rock & Acoustic", {
        {pid::tuneRetuneSpeed, 22}, {pid::eqCharacter, 2}, {pid::eqAir, 34}, {pid::compCharacter, 0},
        {pid::compAmount, 46}, {pid::reverbType, 1}, {pid::reverbMix, 15}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 11}, {pid::delayMix, 10}
    });
    add("Shoegaze Dream", "Rock & Acoustic", {
        {pid::tuneRetuneSpeed, 15}, {pid::eqHighCut, 13000}, {pid::reverbType, 10}, {pid::reverbMix, 44},
        {pid::reverbTime, 4.5f}, {pid::fxOn, 1}, {pid::fx1Type, 4}, {pid::fx1Amount, 26}
    });
    add("Blues Warmth", "Rock & Acoustic", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 5}, {pid::tapeAmount, 42}, {pid::compCharacter, 3},
        {pid::reverbType, 11}, {pid::reverbMix, 18}, {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 20}
    });
    add("Unplugged Close", "Rock & Acoustic", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 0}, {pid::compCharacter, 2}, {pid::compAmount, 30},
        {pid::reverbType, 12}, {pid::reverbMix, 9}
    });

    // ==================== 5. STUDIO STRIPS (14) ====================
    add("Classic Strip", "Studio Strips", {
        {pid::tuneRetuneSpeed, 25}, {pid::eqCharacter, 3}, {pid::compCharacter, 3}, {pid::compAmount, 44},
        {pid::glueAmount, 28}, {pid::tapeAmount, 22}, {pid::reverbType, 1}, {pid::reverbMix, 14}
    });
    add("Clean Broadcast", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::gateAmount, 55}, {pid::gateThreshold, -52}, {pid::eqCharacter, 4},
        {pid::eqLowCut, 90}, {pid::compCharacter, 2}, {pid::compAmount, 48}, {pid::spaceOn, 0}
    });
    add("Podcast Warmth", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::gateAmount, 65}, {pid::gateThreshold, -50}, {pid::eqCharacter, 5},
        {pid::eqLowGain, 2.2f}, {pid::compCharacter, 3}, {pid::compAmount, 52}, {pid::tapeAmount, 22}, {pid::spaceOn, 0}
    });
    add("Warm & Sweet", "Studio Strips", {
        {pid::tuneRetuneSpeed, 28}, {pid::eqCharacter, 5}, {pid::eqLowGain, 1.8f}, {pid::eqAir, 26},
        {pid::compCharacter, 1}, {pid::tapeAmount, 30}, {pid::reverbType, 5}, {pid::reverbMix, 17}
    });
    add("Cut Through", "Studio Strips", {
        {pid::tuneRetuneSpeed, 35}, {pid::eqCharacter, 2}, {pid::eqLowCut, 105}, {pid::eqMidFreq, 3000},
        {pid::eqMidGain, 2.5f}, {pid::eqHighGain, 2.4f}, {pid::compCharacter, 5}, {pid::compAmount, 58}, {pid::exciterAmount, 30}
    });
    add("Tape Classic", "Studio Strips", {
        {pid::tuneRetuneSpeed, 18}, {pid::eqCharacter, 3}, {pid::compCharacter, 3}, {pid::tapeAmount, 58},
        {pid::reverbType, 11}, {pid::reverbMix, 15}
    });
    add("Vibey Warmth", "Studio Strips", {
        {pid::tuneRetuneSpeed, 40}, {pid::eqCharacter, 5}, {pid::eqHighCut, 15000}, {pid::tapeAmount, 40},
        {pid::reverbType, 8}, {pid::reverbMix, 20}, {pid::fxOn, 1}, {pid::fx1Type, 7}, {pid::fx1Amount, 28}
    });
    add("Neutral Polish", "Studio Strips", {
        {pid::tuneRetuneSpeed, 20}, {pid::eqCharacter, 0}, {pid::deesserAmount, 30}, {pid::compCharacter, 2},
        {pid::compAmount, 35}, {pid::glueAmount, 20}, {pid::reverbType, 1}, {pid::reverbMix, 12}
    });
    add("Female Lead Air", "Studio Strips", {
        {pid::tuneRetuneSpeed, 34}, {pid::eqCharacter, 6}, {pid::eqLowCut, 105}, {pid::eqAir, 52},
        {pid::deesserFocus, 7400}, {pid::deesserAmount, 42}, {pid::compCharacter, 1}, {pid::compAmount, 46}
    });
    add("Male Baritone Control", "Studio Strips", {
        {pid::tuneRetuneSpeed, 30}, {pid::eqCharacter, 2}, {pid::eqLowCut, 82}, {pid::eqMidFreq, 280},
        {pid::eqMidGain, -2.5f}, {pid::eqHighGain, 2.2f}, {pid::compCharacter, 0}, {pid::compAmount, 52}
    });
    add("De-Ess Heavy", "Studio Strips", {
        {pid::cleanupOn, 1}, {pid::deesserAmount, 75}, {pid::deesserFocus, 6900}, {pid::eqHighGain, -1.0f}
    });
    add("Tight Gate Strip", "Studio Strips", {
        {pid::cleanupOn, 1}, {pid::gateThreshold, -44}, {pid::gateAmount, 82}, {pid::gateRelease, 85}
    });
    add("Parallel Punch", "Studio Strips", {
        {pid::globalMix, 68}, {pid::compCharacter, 5}, {pid::compAmount, 82}, {pid::glueAmount, 55}, {pid::tapeAmount, 35}
    });
    add("Mastering Shine", "Studio Strips", {
        {pid::tuneOn, 0}, {pid::eqCharacter, 4}, {pid::eqAir, 40}, {pid::glueAmount, 45}, {pid::exciterAmount, 22},
        {pid::reverbType, 12}, {pid::reverbMix, 8}
    });

    // ==================== 6. SPACE & FX (14) ====================
    add("Big Vox Verb", "Space & FX", {
        {pid::reverbType, 0}, {pid::reverbMix, 38}, {pid::reverbTime, 3.2f}, {pid::spaceDuck, 55}
    });
    add("Giant Hall", "Space & FX", {
        {pid::reverbType, 7}, {pid::reverbMix, 44}, {pid::reverbTime, 4.8f}, {pid::spaceDuck, 60}
    });
    add("Moonverb", "Space & FX", {
        {pid::reverbType, 6}, {pid::reverbMix, 42}, {pid::reverbTime, 4.2f}, {pid::reverbTone, 18},
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 25}, {pid::fx1PostSpace, 1}
    });
    add("Ping-Pong Echo", "Space & FX", {
        {pid::reverbMix, 14}, {pid::delayOn, 1}, {pid::delaySyncDiv, 4}, {pid::delayMix, 32},
        {pid::delayFeedback, 48}, {pid::spaceDuck, 50}
    });
    add("Melted Cascade", "Space & FX", {
        {pid::reverbType, 10}, {pid::reverbMix, 48}, {pid::reverbTime, 6.0f}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 7}, {pid::delayMix, 26}, {pid::delayFeedback, 52}, {pid::fxOn, 1},
        {pid::fx1Type, 3}, {pid::fx1Amount, 24}, {pid::fx1PostSpace, 1}
    });
    add("Telephone Booth", "Space & FX", {
        {pid::tuneRetuneSpeed, 45}, {pid::fxOn, 1}, {pid::fx1Type, 10}, {pid::fx1Amount, 92},
        {pid::reverbType, 12}, {pid::reverbMix, 10}
    });
    add("Lo-Fi Cassette", "Space & FX", {
        {pid::eqHighCut, 9500}, {pid::tapeAmount, 65}, {pid::fxOn, 1}, {pid::fx1Type, 9},
        {pid::fx1Amount, 72}, {pid::reverbType, 11}, {pid::reverbMix, 22}
    });
    add("Octave Monster", "Space & FX", {
        {pid::tuneOn, 1}, {pid::tuneRetuneSpeed, 85}, {pid::tuneBendOctave, 0}, {pid::tuneBendFormant, -4},
        {pid::tuneBendMix, 55}, {pid::fxOn, 1}, {pid::fx1Type, 8}, {pid::fx1Amount, 30}
    });
    add("Chipmunk Layer", "Space & FX", {
        {pid::tuneOn, 1}, {pid::tuneRetuneSpeed, 90}, {pid::tuneBendOctave, 2}, {pid::tuneBendFormant, 4},
        {pid::tuneBendMix, 48}, {pid::reverbType, 6}, {pid::reverbMix, 24}
    });
    add("Chorus Dream", "Space & FX", {
        {pid::fxOn, 1}, {pid::fx1Type, 2}, {pid::fx1Amount, 62}, {pid::fx2Type, 1}, {pid::fx2Amount, 38},
        {pid::reverbType, 9}, {pid::reverbMix, 28}
    });
    add("Phaser Space", "Space & FX", {
        {pid::fxOn, 1}, {pid::fx1Type, 4}, {pid::fx1Amount, 58}, {pid::fx1PostSpace, 1},
        {pid::reverbType, 2}, {pid::reverbMix, 30}, {pid::delayOn, 1}, {pid::delayMix, 20}
    });
    add("Arena Stadium", "Space & FX", {
        {pid::reverbType, 13}, {pid::reverbMix, 40}, {pid::reverbTime, 4.5f}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 1}, {pid::delayMix, 20}, {pid::spaceDuck, 65}
    });
    add("Infinite Ethereal", "Space & FX", {
        {pid::reverbType, 10}, {pid::reverbMix, 55}, {pid::reverbTime, 7.5f}, {pid::spaceDuck, 70}
    });
    add("Vintage Slapback", "Space & FX", {
        {pid::tapeAmount, 45}, {pid::reverbType, 11}, {pid::reverbMix, 12}, {pid::delayOn, 1},
        {pid::delaySyncDiv, 11}, {pid::delayMix, 28}, {pid::delayFeedback, 12}
    });
}

} // namespace voxcraft::presets
