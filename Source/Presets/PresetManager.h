#pragma once

#include "../Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
#include <map>
#include <vector>

namespace voxcraft::presets
{

struct Preset
{
    juce::String name;
    juce::String category;
    bool isFactory = true;
    std::map<juce::String, float> values;
};

struct UndoEntry
{
    juce::String description;
    std::map<juce::String, float> beforeState;
    std::map<juce::String, float> afterState;
};

class PresetManager
{
public:
    PresetManager();

    const std::vector<Preset>& getFactoryPresets() const noexcept { return factoryPresets; }
    std::vector<Preset> getUserPresets() const;
    std::vector<Preset> getAllPresets() const;

    static std::map<juce::String, float> captureState(const juce::AudioProcessorValueTreeState& apvts);
    static void applyStateImmediate(juce::AudioProcessorValueTreeState& apvts,
                                    const std::map<juce::String, float>& state);

    bool saveUserPreset(const juce::String& name, const juce::AudioProcessorValueTreeState& apvts);
    bool deleteUserPreset(const juce::String& name);
    static juce::File getUserPresetsDirectory();

    // Undo / Redo stack
    void pushUndo(const juce::String& description,
                  const std::map<juce::String, float>& beforeState,
                  const std::map<juce::String, float>& afterState);
    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
    juce::String getUndoDescription() const;
    juce::String getRedoDescription() const;
    bool undo(juce::AudioProcessorValueTreeState& apvts, juce::String& outDesc);
    bool redo(juce::AudioProcessorValueTreeState& apvts, juce::String& outDesc);
    void clearUndoHistory();

private:
    void buildFactoryPresets();
    static Preset makePreset(const juce::String& name,
                             const juce::String& category,
                             std::initializer_list<std::pair<const char*, float>> overrides);

    std::vector<Preset> factoryPresets;
    std::vector<UndoEntry> undoStack;
    std::vector<UndoEntry> redoStack;
    static constexpr size_t kMaxUndoDepth = 40;
};

} // namespace voxcraft::presets
